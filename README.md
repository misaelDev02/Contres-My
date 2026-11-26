# CS Proto — FPS modular en C (raylib)

Prototipo tipo Counter-Strike con arquitectura **data-driven**: armas, enemigos,
mapas, teclas y ajustes viven en archivos de texto dentro de `data/`. El código
solo contiene *sistemas*. Todo se recarga en caliente con **F5**.

## Compilar y ejecutar
```bash
# 1) raylib 5.5 (una sola vez)
sudo apt install -y build-essential git libgl1-mesa-dev libx11-dev libxrandr-dev libxi-dev libxcursor-dev libxinerama-dev
git clone --depth 1 --branch 5.5 https://github.com/raysan5/raylib.git ~/raylib
cd ~/raylib/src && make PLATFORM=PLATFORM_DESKTOP -j$(nproc)

# 2) el juego
cd csproto
make            # usa ~/raylib/src; si esta en otro lado: make RAYLIB=/ruta/raylib/src
./csproto       # o: make run
```
Si hiciste `sudo make install` de raylib, tambien funciona sin `RAYLIB=`.

## Controles (cambiables en `[keys]` de `data/game.cfg`)
| Accion | Tecla |
|---|---|
| Mover / saltar / caminar | WASD / ESPACIO / SHIFT |
| Disparar / ataque alterno (stab) | Clic izq / Clic der |
| Recargar / Inspeccionar | R / F |
| Armas | 1 2 3 (por slot), E / Q o rueda (ciclar) |
| Pausa | ESC (ENTER continuar, Q salir) |
| Reiniciar | BACKSPACE |
| **Recargar datos en caliente** | **F5** |
| Siguiente mapa | F6 |

Cuchillo: slash 40 de daño, stab 65, y **x3 por la espalda**. Headshot x4 con armas de fuego.

## Arquitectura
```
src/
  main.c                  entrada minima
  core/
    game.c/.h             orquestador: init, loop, pausa, recarga F5, cambio de mapa
    config.c/.h           GameConfig (data/game.cfg) con defaults en codigo
    ini.c/.h              parser .cfg (secciones + clave=valor)
    input.c/.h            input por ACCIONES, teclas desde [keys]
    util.h                helpers comunes
  render/
    renderer.c/.h         shader (luz, especular, niebla), pases mundo / viewmodel
  world/
    map.c/.h              carga de .map, colision, raycast contra el mapa
    world.h               Map + EnemySystem
  entities/
    player.c/.h           movimiento, camara, vida, loadout
    enemy.c/.h            definiciones, director de spawn, IA (melee / ranged), dibujo
  weapons/
    weapon.c/.h           WeaponDef (registro) + Arsenal (maquina de estados)
    viewmodels.c/.h       modelos 3D procedurales por nombre
    combat.c/.h           trazado de balas, melee, dano
  fx/
    fx.c/.h               particulas y trazadoras
    audio.c/.h            sonidos sintetizados por codigo (sin .wav)
  ui/
    hud.c/.h              HUD, radar, feed, pausa
data/
  game.cfg  weapons.cfg  enemies.cfg  maps/*.map
```
Reglas de dependencia: `core/game` conoce a todos; los subsistemas **no** conocen a
`Game`. Las armas no conocen a los enemigos (pasan por `combat`). El input nunca
pregunta por teclas, solo por acciones.

## Como extender

### Nueva arma (solo datos)
Copia una seccion de `data/weapons.cfg`, cambia el id y los numeros, y agregala a
`loadout=` en `game.cfg`. Reutiliza un modelo existente con `model=ak47`.
Para un modelo propio: escribe `VM_MiArma(const ViewAnim*)` en
`weapons/viewmodels.c` y registrala en `TABLE`, luego `model=miarma`.
Escopeta: `pellets=8` + `spread` alto. Sniper: `rate` alto, `mag=5`, `spread=0`.

### Nuevo enemigo (solo datos)
Nueva seccion en `data/enemies.cfg` (`ai=melee|ranged`, hp, velocidad, escala,
colores) y agregalo a `enemy_mix=tipo:peso,...`.
Comportamiento nuevo: agrega valor a `AiKind` y una funcion `AI_Xxx` en `enemy.c`.

### Nuevo mapa (solo datos)
Crea `data/maps/<nombre>.map` (ver `dust.map`). Comandos: `name sky floor fog bounds
player spawn mat box row`. Se detecta solo; cambia con F6 o `map=<nombre>`.

### Nuevo sonido
Entrada en `SOUNDS` y un `case` en `Synth()` (`fx/audio.c`); referencialo desde
`sfx_fire`, `sfx_hit`, etc.

### Nueva accion de input
Valor en `Action` (`input.h`), nombre en `ACTION_NAMES` (`input.c`), tecla por
defecto, y una linea en `[keys]`.

## Pruebas automaticas
```
./csproto --frames 300 --shot out.png --weapon usp --autofire
```
Corre N frames con dt fijo, guarda captura (en la carpeta del ejecutable) y sale.

## Ideas siguientes
Agachado, dinero/tienda, granadas, bomba, navmesh para IA, mapas desde un editor,
multijugador (separar `Game_Update` de render ya deja el camino listo).
