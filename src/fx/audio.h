#ifndef AUDIO_H
#define AUDIO_H
/* Audio 100% procedural: los sonidos se sintetizan al arrancar, no hay
 * archivos .wav. Las armas referencian sonidos por nombre en weapons.cfg
 * (sfx_fire, sfx_hit, ...). Para agregar un sonido: nueva entrada en SOUNDS
 * y un case en Synth(). Nombres: shot_pistol shot_rifle knife_swing knife_hit
 * dry_fire reload hurt tick */
void Audio_Init(float master);
void Audio_Shutdown(void);
void Audio_Play(const char *name, float volume, float pitch);
void Audio_SetMaster(float master);
#endif
