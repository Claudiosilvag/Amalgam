# Proyectiles: unidades Hammer por arma

Tabla de referencia para el aimbot de proyectiles. Junta dos cosas:

- **Velocidad wiki**: la que publica la [wiki de TF2](https://wiki.teamfortress.com/wiki/Projectiles) (consultada el 7 dic 2026; la página dice que su última edición es del 13 oct 2024).
- **Lo que usa el código**: los valores reales de `CProjectileSimulation::GetInfoMain`
  (`Amalgam/src/Features/Simulation/ProjectileSimulation/ProjectileSimulation.cpp`).

## Cómo leer los números

La unidad Hammer (Hu) es la unidad de distancia del motor Source. La conversión que se usa
habitualmente es **1 Hu = 0,75 pulgadas ≈ 1,9 cm**, así que 1000 Hu/s ≈ 68 km/h.

**La velocidad de la wiki no es la que aparece en el código.** Varias armas lanzan el
proyectil hacia adelante *y* le suman un impulso de **200 Hu/s hacia arriba**. La wiki
publica la velocidad resultante; el código guarda solo la componente de adelante:

```
velocidad wiki = raíz(base² + 200²)
```

Por eso el lanzagranadas aparece como 1216,6 en la wiki y como `1200.f` en el código:
√(1200² + 200²) = 1216,55. Lo mismo con el Loch-n-Load (1500 → 1513,3), el Loose Cannon
(1440 → 1453,9), las stickies, los frascos y el Gas Passer.

Sobre la gravedad: las granadas, stickies, frascos, cleavers y pelotas usan **800 fijo**
(`DEFAULT_GRAVITY`), sin importar `sv_gravity`. Las bengalas, flechas, jeringas y el
Sandvich usan un **multiplicador sobre `sv_gravity`**, así que en servidores con la
gravedad cambiada se comportan distinto. Los cohetes y los rayos de energía no tienen
gravedad.

El **hull** es el tamaño de la caja del proyectil que usa la simulación para las
trazas (mitad del lado, en Hu). La **mecha** es el tiempo de vida máximo en segundos.

## Demoman

| Arma | Vel. wiki | Base en el código | +200 arriba | Gravedad | Hull | Mecha |
|---|---|---|---|---|---|---|
| Lanzagranadas | 1216,6 | 1200 | sí | 800 | 5 | 2 s × `fuse_mult` |
| Iron Bomber | 1216,6 | 1200 | sí | 800 | 4 | 2 s × `fuse_mult` |
| **Loch-n-Load** | **1513,3** | **1500** (1200 × 1,25) | sí | 800 | 4 | 2 s × `fuse_mult` |
| Loose Cannon | 1453,9 | 1440 (1200 × 1,2) | sí | 800 | 6 | mecha retenida |
| Stickybomb Launcher | 925,38 – 2409,2 | 900 – 2400 según carga | sí | 800 | 5 | — |
| Quickiebomb Launcher | 930,88 – 2409,2 | 900 – 2400 según carga | sí | 800 | 5 | — |

El hull de las pipas es 4 en vez de 5 cuando el arma trae el atributo `grenade_no_spin`
(las bombas no dan vueltas en el aire): Loch-n-Load e Iron Bomber. Ese mismo atributo
le baja el arrastre a la mitad.

La mecha se redondea hacia arriba a múltiplos de 0,195 s (`GRENADE_CHECK_INTERVAL`),
porque el servidor revisa la mecha cada tanto, no tick a tick.

### Loch-n-Load: cuándo explota y cuándo no

Sus bombas **explotan** contra un enemigo, contra una construcción, o cuando se acaba la
mecha en el aire. Contra **cualquier otra cosa se rompen** sin hacer daño ni empuje. O sea:

- Golpe directo: sirve.
- Splash en el aire (mecha agotada sin tocar nada): sirve.
- Splash contra el suelo o las paredes: **nunca sirve**.

El arma se identifica con `CTFGrenadeLauncher::GetDetonateType()`, que devuelve
`TF_DETONATE_MODE_AIR` (2) solo para el Loch-n-Load. Además tiene **−25 % de radio de
explosión** (el código lo recoge solo con `mult_explosion_radius`).

## Soldier

| Arma | Vel. wiki | Base en el código | Gravedad | Hull |
|---|---|---|---|---|
| Lanzacohetes, Black Box, Original, Rocket Jumper, Beggar's Bazooka | 1100 | 1100 | no | 0 |
| Direct Hit | 1980 | 1100 × 1,8 | no | 0 |
| Liberty Launcher | 1540 | 1100 × 1,4 | no | 0 |
| Air Strike | 1100 | 1100 | no | 0 |
| Cow Mangler 5000 | — | 1100 | no | 0 |

Con la runa de precisión (`TF_COND_RUNE_PRECISION`) los cohetes y las granadas pasan a
**3000** Hu/s.

## Pyro

| Arma | Vel. wiki | Base en el código | Gravedad | Hull | Mecha |
|---|---|---|---|---|---|
| Flare Gun, Detonator, Scorch Shot | 2000 | 2000 | 0,3 × `sv_gravity` | 0 | — |
| Manmelter | 3000 | 3000 | 0,45 × `sv_gravity` | 0 | — |
| Dragon's Fury | 3000 | `tf_fireball_speed` | no | 1 | según distancia |
| Gas Passer | 2009,2 | 2000 (+200 arriba) | 800 | 3 | 2,2 s |
| Llamas del lanzallamas | — | 1000 | no | `tf_flamethrower_boxsize` | 0,285 s |

La bengala del Beggar's Bazooka de Grordbort (`FLAREGUN_GRORDBORT`) usa gravedad
0,45 en vez de 0,3.

## Scout

| Arma | Vel. wiki | Base en el código | Gravedad | Hull | Mecha |
|---|---|---|---|---|---|
| Sandman | 3000 | `tf_scout_stunball_base_speed` | 800 | 3 | 100 s |
| Wrap Assassin | 3000 | `tf_scout_stunball_base_speed` | 800 | 3 | 2,3 s |
| Flying Guillotine | 3000 | 3000 | 800 | 1 × 1 × 10 | 2,2 s |
| Mad Milk, Mutated Milk | 1019,9 | 1000 (+200 arriba) | 800 | 3 | 2,2 s |

La pelota y el cleaver no salen rectos: el código los lanza con la dirección
`adelante × 10 + arriba` normalizada, así que tienen una inclinación propia.

## Sniper

| Arma | Vel. wiki | Base en el código | Gravedad | Hull | Mecha |
|---|---|---|---|---|---|
| Huntsman, Fortified Compound | 1800 – 2600 | 1800 – 2600 según carga | 0,5 → 0,1 × `sv_gravity` | 1 | 10 s |
| Jarate, Self-Aware Beauty Mark | 1017,9 | 1000 (+200 arriba) | 800 | 3 | 2,2 s |

La flecha gana velocidad **y** pierde gravedad con la carga, las dos cosas al mismo tiempo
y las dos completas al segundo de carga.

## Medic

| Arma | Vel. wiki | Base en el código | Gravedad | Hull | Mecha |
|---|---|---|---|---|---|
| Crusader's Crossbow | 2400 | 2400 | 0,2 × `sv_gravity` | 3 | 10 s |
| Jeringas (Syringe Gun, Blutsauger, Overdose) | 1000 | 1000 | 0,3 × `sv_gravity` | 1 | — |

## Engineer

| Arma | Vel. wiki | Base en el código | Gravedad | Hull | Mecha |
|---|---|---|---|---|---|
| Cohete de la sentry (nivel 3) | 1100 | 1100 | no | 0 | — |
| Rescue Ranger | 2400 | 2400 | 0,2 × `sv_gravity` | 1 | 10 s |
| Short Circuit (bola) | 700 | 700 | no | — | 1,2 s |
| Pomson 6000 | 1200 | 1200 | no | 1 | — |
| Righteous Bison | 1200 | 1200 | no | 1 | — |

La bola del Short Circuit tiene **radio 100** y cuesta 65 de metal.

## Otros

| Arma | Vel. wiki | Base en el código | Gravedad | Hull | Mecha |
|---|---|---|---|---|---|
| Sandvich y demás comida | — | 500 | 1 × `sv_gravity` | 17 × 17 × 7 | — |
| Grappling Hook | 1500 | `tf_grapplinghook_projectile_speed` | no | 1,2 | según distancia |

Con la runa de agilidad el gancho sube a 2600 (Soldier y Heavy) o 3000 (el resto).

## Radios de explosión que usa el código

Están en `Definitions.h` y los reparte `CAimbotProjectile::GetSplashRadius`:

| Constante | Valor | Lo usan |
|---|---|---|
| `TF_ROCKET_RADIUS` | 146 | Cohetes, Cow Mangler, stickies |
| `TF_ROCKET_RADIUS_FOR_RJS` | 121 (110 × 1,1) | Salto con cohete |
| `TF_FLARE_DET_RADIUS` | 110 | Detonator, Scorch Shot |
| `JAR_EXPLODE_RADIUS` | 200 | Jarate, Mad Milk, Gas Passer |

Con un lanzacohetes de salto (`rocketjump_attackrate_bonus`) y estando en el aire, el
radio baja un 20 %.

**Ojo: el lanzagranadas y el Loose Cannon no están en esa lista.** Les toca radio 0, y el
aimbot corta la búsqueda de splash en cuanto el radio es 0. Por eso con las cuatro
primarias del Demoman el aimbot **solo busca golpes directos**: nunca calcula splash contra
el suelo, ni splash en el aire, ni ángulos de lob. Las opciones `Splash prediction`,
`Air splash` y `Lob angles` del bind del Demoman no hacen nada para la primaria (para las
stickies sí).

## Arrastre del aire

La simulación física ya aplica el arrastre real. Aparte de eso, para calcular el ángulo
inicial el aimbot usa una aproximación con constantes a mano (`GetDrag` en
`AimbotProjectile.cpp`), interpolada entre la velocidad normal del arma y el tope de
2000 Hu/s del motor:

| Proyectil | Arrastre normal | Arrastre al tope |
|---|---|---|
| Pipa con giro (lanzagranadas) | 0,120 a 1217 | 0,200 a 2000 |
| Pipa sin giro (Loch-n-Load, Iron Bomber) | 0,060 a 1217 | 0,085 a 2000 |
| Bala del Loose Cannon | 0,385 a 1454 | 0,530 a 2000 |
| Sticky | 0,090 a 922 | 0,190 a 2000 |
| Cleaver | 0,310 | — |
| Pelota del Sandman | 0,180 | — |
| Adorno del Wrap Assassin | 0,285 | — |
| Frascos (Jarate, Mad Milk) | 0,057 | — |
| Gas Passer | 0,530 | — |

Con el modificador `Lob angles` se usan otras constantes, bastante más bajas.

Los cohetes, las bengalas, las flechas y las jeringas **no llevan arrastre**: no están en
esa lista y tampoco tienen coeficiente en la simulación física.

**El motor limita la velocidad de los proyectiles a 2000 Hu/s** (`k_flMaxVelocity`), así
que nada vuela más rápido que eso por mucho que diga el atributo.

## Qué proyectiles se pueden desviar o destruir

De la wiki, resumido:

- El airblast desvía casi todo, **menos** los rayos del Righteous Bison y el Pomson 6000 y
  las jeringas.
- Un proyectil desviado cambia de dueño y pasa a hacer daño de minicrítico. Las stickies
  son la excepción: no cambian de dueño.
- La bola del Short Circuit destruye casi todos los proyectiles, menos esos mismos rayos.
- Una sticky ya pegada al suelo se puede destruir también con balas, melee, jeringas, la
  Scottish Resistance, la Quickiebomb, el Detonator y la Scorch Shot.

## Dónde está cada cosa en el código

| Dato | Archivo |
|---|---|
| Velocidad, gravedad, hull, mecha, offset de salida | `Features/Simulation/ProjectileSimulation/ProjectileSimulation.cpp` (`GetInfoMain`) |
| Impulso de 200 hacia arriba y giro inicial | el mismo archivo, en `Initialize` |
| Arrastre de la simulación física (por modelo) | el mismo archivo, en `Initialize` |
| Gravedad de un proyectil que ya está en el mundo | `ProjectileSimulation.h` (`GetGravity`) |
| Arrastre aproximado del aimbot | `Features/Aimbot/AimbotProjectile/AimbotProjectile.cpp` (`GetDrag`) |
| Radios de explosión | el mismo archivo (`GetSplashRadius`) y `SDK/Definitions/Definitions.h` |
| Constantes del motor | `SDK/Definitions/Interfaces/VPhysics.h` (`k_flMaxVelocity`) |
