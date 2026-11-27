#ifndef NAV_H
#define NAV_H
/* Navegacion para bots: rejilla de 1 m construida a partir de los solidos del mapa + BFS.
 * Se construye una sola vez por mapa (Nav_Build es idempotente) y se libera en Map_Free. */
#include "map.h"

#define NAV_CELL 1.0f

void    Nav_Build(Map *m);
void    Nav_Free(Map *m);
Vector3 Nav_Snap(Map *m, Vector3 p);                              /* celda libre mas cercana */
bool    Nav_Next(Map *m, Vector3 from, Vector3 to, Vector3 *out); /* siguiente punto del camino (~3 m adelante) */
#endif
