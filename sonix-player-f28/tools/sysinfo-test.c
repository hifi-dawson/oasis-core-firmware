/* The AP80 Pro Max's and the Surfans F28's model rows and the stock-name lookup in Sonix's sysinfo.c, on the host.
 * Run in an empty directory: it writes usr/resource/... there for each case. From sonix-player:
 *   gcc -g -fsanitize=address,undefined -DHOST_BUILD '-DSTOCK_CONFIG_FILE="usr/resource/config.json"' \
 *       '-DSTOCK_MODEL_FILE="usr/resource/model_info.ini"' -I. \
 *       tools/sysinfo-test.c src/system/device/sysinfo.c -o /tmp/sysinfo-test
 *   mkdir /tmp/sysinfo-run && cd /tmp/sysinfo-run && /tmp/sysinfo-test */
#include "src/system/device/sysinfo.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
const char *storage_sd_root(void) { return NULL; }
const char *tr(const char *key) { return key; }
static void put(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}
int main(void) {
    mkdir("usr", 0755), mkdir("usr/resource", 0755), mkdir("usr/resource/sonix", 0755);
    mkdir("usr/resource/sonix/components", 0755);
    const char *info = "usr/resource/sonix/components/system-info.json", *config = "usr/resource/config.json";
    /* 1. Stock HiBy OS on the AP80: no system-info.json, HiBy's config.json names it. */
    remove(info);
    put(config, "[{\"type\":\"slef\",\"version\":1},{\"type\":\"product\",\"company\":\"Hidizs\",\"device\":\"AP80 PRO MAX\","
                "\"version\":\"1.2\",\"firmware_name\":\"ap80max\"},{\"type\":\"screen\",\"hor\":360,\"ver\":640}]");
    sysinfo_load();
    const sysinfo_model_t *m = sysinfo_model();
    assert(m && !strcmp(m->name, "Hidizs AP80 Pro Max") && !strcmp(sysinfo_device_name(), "Hidizs AP80 Pro Max"));
    assert(m->es9219 && !m->cs43131 && !m->darwin && m->volume_wheel && !m->no_wireless && m->pmic_charger);
    assert(m->panel_width == 360 && m->panel_height == 640 && !strcmp(m->update_stem, "ap80max") && !m->second_slot_host);
    assert(sysinfo_model_by_panel(360, 640) == m);
    /* 2. A Sonix image's own name wins over HiBy's file: an R1 with SonixOS. */
    put(info, "{\"device-name\": \"HiBy R1\", \"OS_version\": \"1.3.0\"}");
    put(config, "[{\"type\":\"product\",\"device\":\"AP80 PRO MAX\"}]");
    sysinfo_load();
    assert(sysinfo_model() && !strcmp(sysinfo_model()->name, "HiBy R1") && !sysinfo_model()->es9219);
    /* 3. A system-info.json naming no device: the lookup fills it. */
    put(info, "{\"OS_version\": \"1.3.0\"}");
    sysinfo_load();
    assert(sysinfo_model() && sysinfo_model()->es9219);
    /* 4. Another player's stock name: no row has it, so no model, as before. */
    remove(info);
    put(config, "[{\"type\":\"product\",\"device\":\"R3PROII\"}]");
    sysinfo_load();
    assert(!sysinfo_model() && !sysinfo_device_name()[0]);
    /* 5. No files at all, as on the PC: no model. */
    remove(config);
    sysinfo_load();
    assert(!sysinfo_model());
    /* 6. The older HiBy OS on the F28: no system-info.json, no config.json, its model_info.ini names it. */
    const char *model_info = "usr/resource/model_info.ini";
    put(model_info, "\xef\xbb\xbf<model>F28</model>\n<type>1</type> // 0 domestic, 1 export\n<version>F28 V2.5</version>\n");
    sysinfo_load();
    m = sysinfo_model();
    assert(m && !strcmp(m->name, "Surfans F28") && !strcmp(sysinfo_device_name(), "Surfans F28"));
    assert(m->es9018k2m && !m->es9219 && !m->cs43131 && !m->darwin && m->volume_wheel && !m->media_keys_swapped);
    assert(m->pmic_charger && !strcmp(m->pmic_bus, "/dev/i2c-2") && !m->update_stem && !m->no_wireless);
    assert(m->panel_width == 320 && m->panel_height == 480 && !m->second_slot_host && !m->sd_root);
    /* 7. config.json, where there is one, before model_info.ini: an AP80 with a stray model_info.ini. */
    put(config, "[{\"type\":\"product\",\"device\":\"AP80 PRO MAX\"}]");
    sysinfo_load();
    assert(sysinfo_model() && sysinfo_model()->es9219);
    remove(config);
    /* 8. A model_info.ini naming a player no row knows, or naming nothing: no model. */
    put(model_info, "<model>X5</model>\n");
    sysinfo_load();
    assert(!sysinfo_model());
    put(model_info, "<model></model>\n");
    sysinfo_load();
    assert(!sysinfo_model());
    remove(model_info);
    /* The rows before it are as they were. */
    put(info, "{\"device-name\": \"HiBy RS2 II\"}");
    sysinfo_load();
    assert(sysinfo_model() && sysinfo_model()->darwin && !sysinfo_model()->es9219 && !sysinfo_model()->stock_name);
    puts("sysinfo: all as they should be");
    return 0;
}
