#ifndef VIEWMODELS_H
#define VIEWMODELS_H
#include "util.h"

typedef struct ViewAnim {
    float equip, kick, reload;
    int   attackMode;
    float attackU, inspectU, boltU;
    float bob, moveAmt, swayX, swayY, time;
    bool  muzzle;
    int   shot;        /* NUEVO: contador de disparos */
} ViewAnim;

typedef void (*ViewModelFn)(const ViewAnim *a);
ViewModelFn ViewModels_Find(const char *name);
void ViewModels_Draw(ViewModelFn fn, const ViewAnim *a);   /* NUEVO */
#endif