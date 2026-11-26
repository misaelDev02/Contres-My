#include "ini.h"
#include <ctype.h>

static char *Trim(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

static void AddSection(Ini *ini, const char *name) {
    if (ini->count == ini->cap) {
        ini->cap = ini->cap ? ini->cap * 2 : 16;
        ini->sections = (IniSection *)realloc(ini->sections, sizeof(IniSection) * (size_t)ini->cap);
    }
    IniSection *s = &ini->sections[ini->count++];
    memset(s, 0, sizeof *s);
    snprintf(s->name, sizeof s->name, "%s", name);
}

bool Ini_Load(Ini *ini, const char *path) {
    memset(ini, 0, sizeof *ini);
    char *text = LoadFileText(path);
    if (!text) { TraceLog(LOG_WARNING, "INI: no se pudo leer '%s'", path); return false; }

    char *p = text;
    while (*p) {
        char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char line[256];
        size_t cp = len < sizeof line - 1 ? len : sizeof line - 1;
        memcpy(line, p, cp); line[cp] = 0;
        p = nl ? nl + 1 : p + len;

        char *s = Trim(line);
        if (!*s || *s == '#' || *s == ';') continue;
        if (*s == '[') {
            char *e = strchr(s, ']');
            if (!e) continue;
            *e = 0;
            AddSection(ini, Trim(s + 1));
        } else if (ini->count > 0) {
            char *eq = strchr(s, '=');
            if (!eq) continue;
            *eq = 0;
            IniSection *sec = &ini->sections[ini->count - 1];
            if (sec->count >= INI_MAX_KV) { TraceLog(LOG_WARNING, "INI: seccion [%s] llena", sec->name); continue; }
            snprintf(sec->kv[sec->count].key, sizeof sec->kv[0].key, "%s", Trim(s));
            snprintf(sec->kv[sec->count].val, sizeof sec->kv[0].val, "%s", Trim(eq + 1));
            sec->count++;
        }
    }
    UnloadFileText(text);
    return true;
}

void Ini_Free(Ini *ini) { free(ini->sections); memset(ini, 0, sizeof *ini); }

const IniSection *Ini_Find(const Ini *ini, const char *name) {
    for (int i = 0; i < ini->count; i++)
        if (strcmp(ini->sections[i].name, name) == 0) return &ini->sections[i];
    return NULL;
}

const char *Ini_Str(const IniSection *s, const char *key, const char *def) {
    if (!s) return def;
    for (int i = 0; i < s->count; i++)
        if (strcmp(s->kv[i].key, key) == 0) return s->kv[i].val;
    return def;
}

void Ini_CopyStr(const IniSection *s, const char *key, char *out, size_t n, const char *def) {
    /* def suele ser el propio buffer de salida (Config_Apply): snprintf con origen y destino
     * solapados es comportamiento indefinido (puede dejar la cadena vacia). Pasar por un temporal. */
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s", Ini_Str(s, key, def));
    snprintf(out, n, "%s", tmp);
}

float Ini_Float(const IniSection *s, const char *key, float def) {
    const char *v = Ini_Str(s, key, NULL); return v ? (float)atof(v) : def;
}
int Ini_Int(const IniSection *s, const char *key, int def) {
    const char *v = Ini_Str(s, key, NULL); return v ? atoi(v) : def;
}
bool Ini_Bool(const IniSection *s, const char *key, bool def) {
    const char *v = Ini_Str(s, key, NULL);
    if (!v) return def;
    return !strcmp(v, "true") || !strcmp(v, "1") || !strcmp(v, "yes") || !strcmp(v, "on");
}
Color Ini_Color(const IniSection *s, const char *key, Color def) {
    const char *v = Ini_Str(s, key, NULL);
    if (!v) return def;
    int r, g, b, a = 255;
    if (sscanf(v, "%d , %d , %d , %d", &r, &g, &b, &a) < 3) return def;
    return (Color){(unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a};
}