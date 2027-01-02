/* 0129（0009 阶段1）：macOS 系统菜单栏桥接。
 * CUI cocoa 仅在 NSApp.mainMenu 为空时建最小主菜单，app 侧接管无需 CUI 补丁。
 * 菜单内容每帧不重建：子菜单经 NSMenuDelegate.menuNeedsUpdate 在展开瞬间从
 * fc_menu_def 求值生成；命中动作只写 shortcuts.pending，由帧循环统一派发。 */
#import <Cocoa/Cocoa.h>
#include "fc_chrome.h"

static const fc_menu_def *g_menus;
static int g_menu_count;
static const fc_chrome_host *g_host;
static fc_chrome_macos_hooks g_hooks;
static NSMutableArray *g_bridges;   /* 持有子菜单 delegate */
static id g_app_bridge;             /* app 菜单（关于）用 */

static NSString *fc_ns_text(ui_text_key key) {
    const char *t = fc_text(key);
    return [NSString stringWithUTF8String:t ? t : ""];
}

/* cui 键位 → NSMenuItem key equivalent；仅 shortcuts 绑定表内的动作有值。 */
static NSString *fc_key_equiv(cui_key k) {
    unichar c = 0;
    if (k >= CUI_KEY_A && k <= CUI_KEY_Z) c = 'a' + (unichar)(k - CUI_KEY_A);
    else if (k >= CUI_KEY_0 && k <= CUI_KEY_9) c = '0' + (unichar)(k - CUI_KEY_0);
    else if (k >= CUI_KEY_F1 && k <= CUI_KEY_F12)
        c = (unichar)(0xF704 + (k - CUI_KEY_F1));   /* NSF1FunctionKey 起连续；
            Function 修饰标志仅限系统菜单项，普通项设置会被 AppKit 拒绝并告警 */
    else if (k == CUI_KEY_MINUS) c = '-';
    else if (k == CUI_KEY_EQUAL) c = '=';
    else if (k == CUI_KEY_TAB) c = '\t';
    else if (k == CUI_KEY_PAGE_UP) c = 0xF71C;
    else if (k == CUI_KEY_PAGE_DOWN) c = 0xF71D;
    if (!c) return nil;
    return [NSString stringWithCharacters:&c length:1];
}

static void fc_apply_binding(NSMenuItem *item, fc_action action) {
    int mods = 0;
    cui_key key = CUI_KEY_NONE;
    if (!fc_shortcut_key_for(action, &mods, &key)) return;
    unsigned flags = 0;
    if (mods & CUI_MOD_SHIFT) flags |= NSEventModifierFlagShift;
    if (mods & CUI_MOD_CTRL) flags |= NSEventModifierFlagControl;
    if (mods & CUI_MOD_ALT) flags |= NSEventModifierFlagOption;
    if (mods & CUI_MOD_SUPER) flags |= NSEventModifierFlagCommand;
    NSString *ke = fc_key_equiv(key);
    if (!ke) return;
    item.keyEquivalent = ke;
    item.keyEquivalentModifierMask = flags;
}

@interface FCMenuBridge : NSObject <NSMenuDelegate> {
@public
    NSInteger menuIndex;   /* fc_menus 下标；-1＝最近打开子菜单 */
}
@end

@implementation FCMenuBridge

- (void)menuNeedsUpdate:(NSMenu *)menu {
    [menu removeAllItems];
    if (menuIndex < 0) {   /* 文件›最近打开：扁平子菜单 */
        for (int i = 0; i < g_hooks.recent_count(); i++) {
            NSString *path = [NSString stringWithUTF8String:g_hooks.recent_get(i)];
            NSMenuItem *it = [menu addItemWithTitle:path action:@selector(fcOpenRecent:)
                                     keyEquivalent:@""];
            it.target = self;
        }
        if (!g_hooks.recent_count()) {
            NSMenuItem *none = [menu addItemWithTitle:fc_ns_text(UI_NO_RECENT)
                                               action:nil keyEquivalent:@""];
            none.enabled = NO;
        }
        [menu addItem:[NSMenuItem separatorItem]];
        NSMenuItem *clear = [menu addItemWithTitle:fc_ns_text(UI_CLEAR_RECENT)
                                            action:@selector(fcClearRecent:) keyEquivalent:@""];
        clear.target = self;
        return;
    }
    const fc_menu_def *m = &g_menus[menuIndex];
    for (int i = 0; i < m->count; i++) {
        const fc_menu_item_def *it = &m->items[i];
        if (it->visible && !it->visible(g_host->app)) continue;
        if (it->separator_before) [menu addItem:[NSMenuItem separatorItem]];
        if (it->kind == FC_MENU_SPECIAL) {
            if (it->label_key != UI_RECENT_PROJECTS) continue;
            NSMenuItem *ri = [menu addItemWithTitle:fc_ns_text(it->label_key)
                                             action:nil keyEquivalent:@""];
            NSMenu *rs = [[NSMenu alloc] initWithTitle:fc_ns_text(it->label_key)];
            FCMenuBridge *rb = [[FCMenuBridge alloc] init];
            rb->menuIndex = -1;
            rs.delegate = rb;
            rs.autoenablesItems = NO;
            [g_bridges addObject:rb];
            ri.submenu = rs;
            continue;
        }
        const char *label = fc_text(it->label_key);
        if (it->label_key_alt && it->alt_pred && it->alt_pred(g_host->app))
            label = fc_text(it->label_key_alt);
        NSMenuItem *mi = [menu addItemWithTitle:[NSString stringWithUTF8String:label]
                                         action:@selector(fcAction:) keyEquivalent:@""];
        mi.target = self;
        mi.representedObject = @(it->action);
        mi.enabled = !(it->disabled && it->disabled(g_host->app));
        mi.state = (it->checked && it->checked(g_host->app))
                       ? NSControlStateValueOn : NSControlStateValueOff;
        fc_apply_binding(mi, it->action);
    }
}

- (void)fcAction:(NSMenuItem *)sender {
    fc_action action = (fc_action)[sender.representedObject integerValue];
    if (action != FC_ACTION_NONE && g_hooks.queue_action) g_hooks.queue_action(action);
}

- (void)fcOpenRecent:(NSMenuItem *)sender {
    g_hooks.recent_open([[sender title] UTF8String]);
}

- (void)fcClearRecent:(NSMenuItem *)sender {
    (void)sender;
    g_hooks.recent_clear();
}

@end

/* 按活动语言设置 app 菜单显示名（中文"方寸"/英文"Fangcun"）。
   非 .app 运行时标题取包名/进程名：launch 后仅 setProcessName 不刷新已实现
   的菜单栏（CUI 初始化即按启动名实现），故需覆写 CFBundleName 并对已存在的
   菜单栏首项直接 setTitle（探针实证 setMainMenu 替换不重算粗体标题）。 */
static NSString *fc_mac_app_name(void) {
    return strncmp(fc_bundle_active()->code, "zh", 2) == 0 ? @"方寸" : @"Fangcun";
}

/* 按时间差多次回写 app 菜单标题。实测：系统 app 菜单的加粗标题仅在标题值
   发生变更时才推送到显示（写入相同值显示不更新，写入不同值立即生效并保持），
   故先置空再写回目标名，强制触发变更事件；且重建后的首次写入可能被
   AppKit 用启动期注册的应用名再同步覆盖，需按时间差补写多次。 */
static void fc_schedule_title_writes(NSString *name) {
    static const double delays[] = {0.1, 1.0, 3.0};
    for (size_t i = 0; i < sizeof delays / sizeof *delays; i++) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,
                       (int64_t)(delays[i] * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
            NSMenu *main = NSApp.mainMenu;
            if (main && main.numberOfItems > 0) {
                NSMenuItem *app_item = [main itemAtIndex:0];
                if (![name isEqualToString:app_item.title]) {
                    [app_item setTitle:name];
                } else {
                    [app_item setTitle:@""];   /* 同值不触发变更事件，先置空 */
                    [app_item setTitle:name];
                }
            }
        });
    }
}

void fc_chrome_macos_preflight(void) {
    NSString *app_name = fc_mac_app_name();
    [NSProcessInfo processInfo].processName = app_name;
    NSDictionary *d = [NSBundle mainBundle].infoDictionary;
    if ([d isKindOfClass:[NSMutableDictionary class]])
        [(NSMutableDictionary *)d setObject:app_name forKey:@"CFBundleName"];
    if (NSApp.mainMenu && NSApp.mainMenu.numberOfItems > 0) {
        [[NSApp.mainMenu itemAtIndex:0] setTitle:app_name];
        fc_schedule_title_writes(app_name);
    }
}

static void fc_mac_rebuild_all(void) {
    NSString *app_name = fc_mac_app_name();
    /* 渲染出的粗体标题读 NSRunningApplication 名称（跟 processName/CFBundleName），
       item.title 属性只是兜底——二者都必须改，缺一标题就不动。 */
    [NSProcessInfo processInfo].processName = app_name;
    NSDictionary *d = [NSBundle mainBundle].infoDictionary;
    if ([d isKindOfClass:[NSMutableDictionary class]])
        [(NSMutableDictionary *)d setObject:app_name forKey:@"CFBundleName"];

    NSMenu *bar = [[NSMenu alloc] init];
    NSMenuItem *appTop = [[NSMenuItem alloc] initWithTitle:app_name action:nil keyEquivalent:@""];
    [bar addItem:appTop];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@""];
    NSMenuItem *about = [appMenu addItemWithTitle:fc_ns_text(UI_ABOUT)
                                           action:@selector(fcAction:) keyEquivalent:@""];
    about.target = g_app_bridge;
    about.representedObject = @(FC_ACTION_ABOUT);
    [appMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *quit = [appMenu addItemWithTitle:fc_ns_text(UI_EXIT)
                                         action:@selector(fcAction:) keyEquivalent:@"q"];
    quit.target = g_app_bridge;
    quit.representedObject = @(FC_ACTION_EXIT);   /* 走帧循环退出流程，含未保存确认 */
    appTop.submenu = appMenu;

    [g_bridges removeAllObjects];
    for (int i = 0; i < g_menu_count; i++) {
        NSString *title = fc_ns_text(g_menus[i].title_key);
        NSMenuItem *top = [bar addItemWithTitle:title action:nil keyEquivalent:@""];
        NSMenu *sub = [[NSMenu alloc] initWithTitle:title];
        FCMenuBridge *b = [[FCMenuBridge alloc] init];
        b->menuIndex = i;
        sub.delegate = b;
        sub.autoenablesItems = NO;
        [g_bridges addObject:b];
        top.submenu = sub;
    }
    [NSApp setMainMenu:bar];
    [bar itemAtIndex:0].title = app_name;
    /* 直后的单一 setTitle 可能不触发显示更新或被再同步覆盖，
       按时间差补写（详见 fc_schedule_title_writes 注释）。 */
    fc_schedule_title_writes(app_name);
}

bool fc_chrome_macos_install(const fc_menu_def *menus, int count,
                             const fc_chrome_host *host,
                             const fc_chrome_macos_hooks *hooks) {
    if (!menus || count <= 0 || !host || !hooks) return false;
    g_menus = menus;
    g_menu_count = count;
    g_host = host;
    g_hooks = *hooks;
    if (!g_bridges) g_bridges = [[NSMutableArray alloc] init];
    if (!g_app_bridge) g_app_bridge = [[FCMenuBridge alloc] init];
    fc_chrome_macos_preflight();   /* 先改包名/进程名，setMainMenu 后 setTitle 兜底 */
    fc_mac_rebuild_all();
    return true;
}

void fc_chrome_macos_rebuild(void) {
    if (g_menus) fc_mac_rebuild_all();
}

/* 0130（0010 阶段2b）：macOS 自绘标题条。fullSizeContentView 下内容区
 * 延伸到标题栏下，32px 带由本函数绘制（流式首元素）；红绿灯保持原生，
 * 拖动（手动平移 frameOrigin）与双击缩放由 CUI cocoa 补丁的带区路由。
 * 带高上报由宿主在调用后执行（避免无头测试直链本对象时缺符号）。 */
void fc_chrome_macos_draw_title_bar(cui_ctx *ui, void *app_v, const char *title) {
    (void)app_v;
    float H = 32.0f;
    cui_draw_rect(ui, (cui_rect){ 0, 0, cui_viewport_size(ui).x, H },
                  (cui_corners){ 0, 0, 0, 0 }, CUI_COLOR_SURFACE);
    if (title && title[0]) {
        cui_row(ui, .id = "fc-caption", .width = CUI_FILL, .height = CUI_PX(H),
                .pad_left = 80) {   /* 红绿灯占左端约 70px，标题让位 */
            cui_text_ex(ui, title, &(cui_text_opts){ .color = CUI_COLOR_TEXT_SECONDARY,
                                                      .size = 13.0f, .nowrap = true });
        }
    }
}
