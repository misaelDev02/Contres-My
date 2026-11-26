#ifndef INI_H
#define INI_H
/* Parser minimo de archivos .cfg estilo INI:
 *   [seccion]
 *   clave=valor
 * Lineas que empiezan con # o ; son comentarios. Todas las consultas son
 * NULL-safe y devuelven el valor por defecto si falta la clave/seccion. */
#include "util.h"

#define INI_MAX_KV 48

typedef struct { char key[32]; char val[128]; } IniKV;
typedef struct { char name[32]; IniKV kv[INI_MAX_KV]; int count; } IniSection;
typedef struct { IniSection *sections; int count, cap; } Ini;

bool Ini_Load(Ini *ini, const char *path);
void Ini_Free(Ini *ini);
const IniSection *Ini_Find(const Ini *ini, const char *name);

const char *Ini_Str(const IniSection *s, const char *key, const char *def);
void  Ini_CopyStr(const IniSection *s, const char *key, char *out, size_t n, const char *def);
float Ini_Float(const IniSection *s, const char *key, float def);
int   Ini_Int(const IniSection *s, const char *key, int def);
bool  Ini_Bool(const IniSection *s, const char *key, bool def);
Color Ini_Color(const IniSection *s, const char *key, Color def); /* "r,g,b[,a]" */
#endif
