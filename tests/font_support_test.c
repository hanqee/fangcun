#include "../src/font_support.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    assert(argc == 2);
    cui_app *app = cui_app_create(&(cui_app_desc){ .title = "Font test", .hidden = true });
    assert(app);
    fc_font_source source = fc_font_setup(cui_app_ui(app));
    int expected = atoi(argv[1]);
    assert((int)source == expected);
    if (source == FC_FONT_BUNDLED) {
        cui_text_metrics han = cui_measure_text(cui_app_ui(app), CUI_FONT_BODY, 16, "方寸", -1);
        cui_text_metrics code = cui_measure_text(cui_app_ui(app), CUI_FONT_MONO, 16, "int main", -1);
        assert(han.width > 0 && code.width > 0);
    }
    printf("PASS: font source %d\n", source);
    cui_app_destroy(app);
    return 0;
}
