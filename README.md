# Kiri

Juego de acción y aventura en mundo abierto: Japón, 1868. Un chico corriente de 19 años acaba entre
samuráis. Hecho sobre **Angelical Engine**, un motor propio en C++20 + Vulkan (repositorio privado, en
`angelical/` como submódulo). Todo el código, los modelos y las animaciones son originales; las fotos
de las texturas tienen sus créditos en [assets/source_photos/CREDITS.md](assets/source_photos/CREDITS.md).

## Compilar

Requisitos: Windows, Visual Studio 2022 (o Build Tools) con "Desktop development with C++"
(incluye CMake y Ninja). **No hace falta el Vulkan SDK**: CMake descarga Vulkan-Headers, volk,
VMA, SDL3, glm, Box3D y glslang (para compilar los shaders) la primera vez.

El motor es un submódulo **privado**: hace falta acceso a su repositorio.

```
git clone --recursive https://github.com/Digon-SK/Kiri.git
build.bat            (Release)
build.bat Debug
```

(Si ya está clonado sin el motor: `git submodule update --init`.)

Resultado: `build\bin\horizonte_game.exe` junto con `shaders\*.spv` y `engine.ini`.

Argumentos: `--validation` (capas de validación si están instaladas), `--potato`, `--ultra`.

El ejecutable lee `build\bin\engine.ini`. Cada compilación lo sobrescribe con el `engine.ini`
de la raíz, así que los cambios permanentes van en el de la raíz. La documentación del render, la
iluminación, el post-procesado y la arquitectura está en el README del motor.

## El juego (primer hito)

Japón feudal estilizado en mundo abierto. Se empieza en un santuario (torii, faroles, haiden).
Alrededor, en el bosque, hay tres campamentos de ronin (hoguera, tiendas, cajas físicas). El objetivo
de momento es derrotarlos a todos. La vegetación es procedural: pinos, cerezos, arces, bambú,
rocas y higanbana, con viento y colisión. El pasto de tarjetas con transparencia (hierba, susuki y
carrizo) está desactivado de momento: `kGrassCards` en `game/JapanFlora.cpp`.

### Movimiento por animación, física solo para el ragdoll (como los peatones de GTA SA)
Los personajes no son cuerpos físicos. Cada uno tiene un **controlador cinemático**
([CharacterController](angelical/engine/anim/CharacterController.h)): gravedad, salto, escalones,
deslizamiento contra paredes y troncos, y empuje de cajas. Lo mueve la **animación**.
- Hay clips de andar, trotar y esprintar que se mezclan según el *move blend ratio*, con la fase
  sincronizada. La velocidad sale de los propios clips.
- Encima va una capa de tren superior: postura con la katana, guardia, ataques, esquiva, salto,
  reacción a golpes y levantarse. Las tiene [SamuraiAnims](game/SamuraiAnims.cpp).
- **Estilo de animación inspirado en ICO** (animaciones propias, hechas por código; no se copia
  ningún dato del juego): de pie relajado respira, carga el peso en una pierna y mira a un lado y
  a otro; al correr el tronco se vuelca hacia delante con la cabeza por delante del cuerpo, los
  brazos doblados y sueltos bombean abiertos, la cadera se mece y cada zancada rebota. Salto con
  impulso de brazos, piernas recogidas y brazos abiertos al caer, y aterrizaje amortiguado. Los
  tajos ligeros son amplios, a una mano, y el cuerpo sigue girando tras el corte.
- Inclinación procedural: el cuerpo se vuelca hacia dentro en las curvas (más cuanto más rápido) y
  hacia delante al arrancar.
- La katana va **envainada** mientras todo está en calma y se desenvaina al atacar, guardar, fijar
  objetivo o recibir un golpe; vuelve a la vaina tras 5 s tranquilos. Envainada, los brazos se
  balancean libres; desenvainada, la postura chudan se funde encima.
- La física del cuerpo solo entra en tres casos:
  - **Golpe fuerte, choque de katanas o guardia rota:** el personaje pasa a **active ragdoll**
    durante 0,6–1 s. Sus músculos persiguen una pose de reacción. Si sigue de pie, vuelve a la
    animación. Si cae, queda flácido y luego se levanta con animación desde esa postura.
  - **Muerte:** ragdoll flácido permanente.
  - **Tecla K (sandbox):** derriba a los ronin cercanos.
- El esqueleto de 13 huesos ([HumanSkeleton](angelical/engine/anim/HumanSkeleton.h)) es el mismo para la
  animación (cinemática directa) y para el ragdoll. El ragdoll se crea desde la pose animada, con
  sus velocidades, y la pose se puede leer de vuelta desde los cuerpos.

### Combate
Los dos bandos usan el mismo `Samurai`: katana y máquina de estados (preparado → amago → golpe →
recuperación, más guardia, tambaleo, esquiva y muerte).
- La hoja sigue arcos de corte (kesa-giri, shomen) definidos respecto a hacia dónde mira el personaje.
- El impacto se calcula barriendo la hoja contra las cápsulas de los huesos: las de la animación
  o, durante el ragdoll, las de la física.
- Bloquear gasta estamina. Si se acaba, la guardia se rompe.
- Una guardia puesta justo a tiempo es una **parada** que deja al rival expuesto.
- Si dos golpes se cruzan, las katanas chocan.
- Hay pausa de impacto, temblor de cámara y chispas.
- El golpe pesado de un ronin se anuncia con un brillo rojo en la hoja.

## Controles (estilo GTA San Andreas)

| Tecla | Acción |
|---|---|
| WASD · Ratón | Mover (relativo a la cámara) · orbitar la cámara |
| Alt · Espacio | Caminar · esprintar (gasta estamina) |
| Shift | Saltar (con preparación: el impulso llega 0,18 s después parado, 0,08 s corriendo; ~0,5 m de alto parado y ~0,6 m corriendo). Con objetivo fijado: **guardia** (a tiempo = parada) |
| Clic izq. · F | Corte rápido (combo alterno) · corte pesado |
| Clic der. (mantener) | Fijar objetivo: se mueve en lateral mirando al rival |
| C · Clic central | Esquivar · mirar atrás |
| V · Rueda | Zoom de cámara (cerca/media/lejos) · ajuste fino |
| Tab · H · Esc | Liberar ratón · ayuda · salir |
| G / B / K | Sandbox: ronin · lanzar caja · ronin sin fuerza |
| F1 / F2 / F3 | Estilo (gráfico / moderno / PS2 estilizado / PS2 clásico) · iluminación · bloom |
| F5 / F6 / F7 / F8 | Color YCbCr · contornos · vértices PSX · profundidad de campo |
| F9 / F10 / F11 / F12 | Calidad · wireframe · pantalla completa · vsync |
| [ / ] · T · P | Hora −1/+1 · velocidad del tiempo · pausar física |
| 1–4 · N · + / − | Escala de render · límite de FPS · gamma |
| **M** | **Mapa** (el juego se pausa): rueda = zoom, arrastrar o WASD = mover, clic derecho = viajar, M/Esc = cerrar |
| Inicio | Cámara libre de desarrollo (WASD, Q/E, Shift) |
| Y | Trails (estelas) sí/no |
| **Ctrl+M** | **Menú de depuración**: efectos, luz/MatFX y editor del timecyc (ver "Menú de depuración") |

### Mapa (M)
Mapa de Japón a pantalla completa, como el menú de mapa de los sandbox de la época
([MapScreen.cpp](game/MapScreen.cpp)):
- **Imagen.** Se hornea al arrancar desde el mapa del mundo (1536×1536 con mipmaps, unos 90 ms). Usa
  el color pintado del suelo con relieve sombreado desde el noroeste, el mar y los lagos coloreados
  por profundidad y la costa marcada.
- **Encima:** cuadrícula de longitud/latitud que se adapta al zoom, barra de escala en km, los lugares
  del recorrido, el santuario y los campamentos, y una flecha con tu posición y dirección (roja a pie,
  azul en vuelo).
- **Bajo el cursor:** bioma, coordenadas reales y altitud o profundidad.
- **Viajar.** El clic derecho lleva allí al instante. En vuelo conservas la altura sobre el suelo
  (mínimo 40 m). A pie, el samurái se coloca cuando la colisión del terreno del destino ya está
  generada; no se puede viajar a pie al agua.
- **Técnica.** La UI admite una imagen (`UiRenderer::setImage` / `image`) y triángulos girados.

### Exploración libre (`--explorar`)
`horizonte_game.exe --explorar` (o `HZ_EXPLORE=1`) arranca sin ronin, volando sobre el santuario.
Hay un acceso directo en el escritorio, "Explorar Japón (Proyecto Samurái)", que lo abre así.
- Volar: WASD, Q/E para bajar/subir, Shift para ir rápido y rueda para la velocidad de vuelo.
- **Inicio** baja a pie justo debajo de la cámara y vuelve a volar.
- El HUD muestra el bioma, las coordenadas, la altura del suelo y la altura de vuelo.

### Cámara y control "a lo San Andreas"
En el código "reverseado" de SA (`gta-reversed`) la cámara a pie (`CCam::Process_FollowPed_SA` y
`Process_FollowPedWithMouse`) **no está reverseada**: solo hay llamadas al ejecutable original. Así que
la cámara es una implementación propia que reproduce su comportamiento
([ThirdPersonCamera.cpp](game/ThirdPersonCamera.cpp)):
- Personaje centrado y tres niveles de zoom con V.
- Si se corre sin tocar el ratón, la cámara se recoloca detrás.
- Mirar atrás con el botón central.
- Colisión en cono que acerca la cámara al instante y la aleja despacio.
- Retraso de posición y un poco más de FOV y distancia al esprintar.

El movimiento sí sigue a `CTaskSimplePlayerOnFoot::PlayerControlZelda`, que está reverseado:
- La dirección se toma relativa a la orientación de la cámara.
- El *move blend ratio* sube con aceleración limitada (0,07 por tick de 1/50 s): 0 quieto,
  1 andar, 2 trotar, 3 esprintar.
- Por defecto se trota.

### Animaciones propias del protagonista (sin arma desenvainada)
Un chico corriente de 19 años que acaba entre samuráis, no un guerrero: animación naturalista con la
filosofía de Team Ico (peso, inercia, movimiento secundario, pequeñas imperfecciones), sin copiar nada.
Todo es original y se distribuye:
- [anim_protagonista.py](tools/anim_protagonista.py) escribe cada animación con curvas (ángulos por fase y
  puntos clave), no con poses de otro juego, y la hornea sobre cualquier esqueleto humanoide en T:
  `python tools/anim_protagonista.py` → `assets/anim/protagonista.hzanim`, sobre el esqueleto propio
  **HZH** ([hz_anim_lib.py](tools/hz_anim_lib.py): 27 huesos, 1,72 m, hombros más anchos que la cintura;
  pelvis, tres de columna, cuello, cabeza, ojos, clavículas, brazos, manos, dedos, pulgares, piernas y
  puntas). Formato `HZANIM01`: esqueleto en reposo + clips con giro y posición locales por fotograma.
- **Identidad corporal común** (`BODY`): cabeza un poco adelantada, hombros algo caídos y hacia delante,
  brazos separados del cuerpo, manos sueltas a medio cerrar, pequeñas asimetrías (el brazo derecho
  bracea un 12 % más, el pie izquierdo sale más abierto, de pie carga el peso en la derecha). Todas las
  animaciones parten de ella, así que no parecen hechas por separado.
- `idle` (bucle de 12 s, no se nota que se repite): respira 15 veces por minuto (pecho y hombros), el peso
  pasa a la pierna izquierda y vuelve (la rodilla libre cede y la cadera cae de ese lado), el pie libre se
  recoloca, mira dos veces (los ojos primero, la cabeza llega con un pequeño sobrepaso y el tronco la sigue
  más tarde), encoge un hombro, abre y cierra una mano, y el cuerpo se mece un poco sobre los tobillos.
- `andar` (1,7 m/s, 124 pasos/min), `trote` (4,2 m/s, 169 pasos/min, zancada 1,5 m) y `carrera` (5,9 m/s,
  176 pasos/min, zancada 2 m): curvas de cadera, rodilla y tobillo por fase, giro, caída y balanceo de la
  pelvis, contrarrotación del pecho, brazos que se retrasan respecto a las piernas y cabeza y hombros que
  acusan cada apoyo un instante después. El pie apoyado **rueda** sobre el punto que toca el suelo (talón,
  luego planta) sin resbalar y a la velocidad del cuerpo (IK de dos huesos); la pelvis la sostiene la
  pierna apoyada (la rodilla cede al cargar el peso) y baja en el doble apoyo si la zancada no llega; en el
  vuelo sigue una parábola de caída libre. Bote: 7 / 5 / 6 cm; tronco: 2,5° / 8,5° / 13°. Trote sin técnica
  de atleta (codos que no se quedan fijos, brazos que cruzan un poco, manos medio abiertas); carrera con
  esfuerzo (hombros algo subidos, cabeza adelantada) sin la pose de velocista de los juegos de acción.
- Salto: `salto_prep` (anticipación: el centro de gravedad baja y va adelante, brazos atrás; luego todo se
  extiende, los brazos suben y los talones se levantan; termina en el despegue), `salto_aire` (piernas que
  se recogen y se estiran para recibir el suelo, brazos que buscan el equilibrio sin ir a la vez),
  `salto_caer` (talón tras la punta, rodillas, cadera y tronco absorben a los 0,1 s, recuperación con un
  pequeño sobrepaso y los brazos terminando después). Corriendo: `saltoc_aire` (zancada en el aire: se
  impulsa con la izquierda y recibe con la derecha) y `saltoc_caer`. Además `caer_fuerte` (caídas de más
  de 1,8 m: flexión profunda y traspié), `caida` (caer sin haber saltado: brazos abiertos, mirada abajo) y
  `parar` (frenazo: el cuerpo se va atrás al clavar el pie, el de atrás se junta, los brazos siguen por
  inercia y el tronco se pasa un poco adelante antes de quedarse quieto).
- Pendiente: el juego aún no lee `protagonista.hzanim` para su personaje de 13 huesos (sigue con
  [SamuraiAnims](game/SamuraiAnims.cpp)). Ya está preparada la parte del juego que las usará: preparación
  del salto durante el retraso del impulso, fase aérea guiada por la velocidad vertical, aterrizaje según
  la altura y si corría, frenazo tras correr, inclinación por aceleración y en las curvas.

### Herramientas de prueba (variables de entorno)
- `HZ_SLOWMO=0.1`: cámara lenta (escala el tiempo de todo el juego).
- `HZ_SAMURAI_DEMO=1`: duelo automático con un ronin delante, con cámara lateral y log de golpes.
- `HZ_CHAR_VIEW=angulo,distancia,altura[,ratio[,accion[,encima]]]`: cámara que orbita al jugador (0 = de
  frente) para revisar modelo y animaciones; con `ratio` (0–3) corre en círculo, y `accion`
  repite a = tajos ligeros, h = pesados, j = saltos, g = guardia, d = esquivas, c = suelta tres cajas.
  `encima` sube la cámara esos metros mirando al jugador, y quita el HUD.
- `HZ_SCREENSHOT=ruta` con `HZ_SCREENSHOT_TIMES=t1,t2,...`: ráfaga de capturas en esos segundos de juego
  (`ruta.0.ppm`, `ruta.1.ppm`...).
- `HZ_INPUT_SCRIPT=1`: recorrido scriptado de controles (andar, esprintar, girar, zoom, fijar,
  atacar, guardia) inyectando entrada en `Input`, con log de estado.
- `HZ_TOUR=1`: recorrido automático por los biomas del mapa de Japón (cámara libre, una parada
  cada 9 s). `F10` salta a la siguiente parada a mano.
- `HZ_MAP_DEMO=1`: abre el mapa, viaja al Fuji y vuelve a abrirlo con zoom (prueba del mapa).
- `HZ_SPAWN=lon,lat`: aparece en esas coordenadas reales (p. ej. `HZ_SPAWN=130.53,30.34` = Yakushima).
- `HZ_PERF_BISECT=1`: a partir de los 16 s apaga por turnos vegetación, sombras, bloom, HUD,
  personajes, props y contornos, y mide el tiempo por frame.
- `HZ_TOUR_STOP=n`: abre el juego directamente en la parada `n` del recorrido (0 = Fuji, 1–6 =
  parajes, 9 = Tottori…).
- `HZ_NO_INPUT=1`: ventana fuera de la pantalla, sin foco y sin teclado ni ratón (capturas
  automáticas sin molestar a quien usa el PC).
- `HZ_EDO_VIEW=x,z,mx,mz[,h]`: cámara libre en Edo, en metros locales (origen en el castillo, x este,
  z sur), mirando hacia `(mx,mz)` a `h` m sobre el suelo. Las paradas 26–31 del recorrido son
  los miradores de Edo.
- `HZ_EDO_VIEW` acepta un sexto valor, el cabeceo en grados, para vistas aéreas
  (p. ej. `0,0,0,-1000,3000,-25`).
- `HZ_GEO_VIEW=lon,lat,milon,milat[,h[,cabeceo]]`: igual que `HZ_EDO_VIEW`, pero en grados de
  longitud y latitud. Sirve para revisar cualquier bioma de Japón
  (p. ej. `139.50,36.70,139.49,36.77,25,-18` para el otoño de Nikko).
- `HZ_HOUR=h`: hora de inicio (p. ej. `HZ_HOUR=18.5` para el atardecer).
- `HZ_DEBUG_MENU=0|1|2`: abre el menú de depuración en esa página al arrancar (`HZ_DEBUG_MENU_SEL=n`
  elige la fila; `HZ_DEBUG_MENU_SAVE=1` guarda nada más abrirlo, para probar el guardado).
- `HZ_TIMECYC=ruta`: usa otro archivo de timecyc (al guardar no se copia al árbol de fuentes).
- `HZ_EDO_DUMP=dir`: vuelca las alturas (`edo_nat.bin`, `edo_h.bin`) y las piezas (`edo_items.txt`)
  de Edo para dibujar el plano fuera del juego.

El título de la ventana muestra un desglose de CPU por frame: juego, vegetación, colisión de
terreno, física, encolado y render (que incluye la espera a la GPU).

## El mapa: Japón (escala 1:40)
`tools/japan_map.py` hornea `assets/world/japan.hzmap` (3072² texeles, ~57 km de lado) a partir de
datos geográficos simplificados: costas reales de las islas, cordilleras, volcanes, llanuras,
lagos y biomas. Las Ryukyu se acercan a Kyushu, como en el recuadro de los mapas. El motor carga
el mapa (`world/WorldMap`), lo muestrea con interpolación bicúbica y añade detalle procedural según
la rugosidad de cada zona. Sin el archivo, el terreno vuelve a ser procedural e infinito.

- **Relieve**: las cordilleras solo marcan dónde hay montaña y cuánta altura. La forma la da un
  ruido con erosión (crestas y valles ramificados) más una erosión térmica. La escala horizontal
  (1:40) es mucho mayor que la vertical (~×6 sobre la real), así que las laderas son tendidas: el
  Fuji mide ~840 m con ~1,4 km de radio.
- **Biomas** (25): templado (satoyama), pradera, bosque mixto caducifolio, laurisilva, cedros, hayedos, boreal,
  alpino, volcánico, bambusal, subtropical, manglar, cedros milenarios (Yakushima, Kumano), mar de árboles
  (Aokigahara), dunas (Tottori), karst (Akiyoshidai), humedal (Kushiro, Oze, Sarobetsu), monstruos de escarcha
  (Zao, Hakkoda), colinas de flores (Furano), otoño (Nikko), pinar costero, praderas de susuki (Aso,
  Sengokuhara), infiernos (Beppu), valle de cerezos (Yoshino) y ciudad (Edo). El suelo toma el color pintado
  de cada bioma.
- **Mosaico de vegetación**: se reparte por región (latitud) y altura, como los pisos de vegetación reales.
  Las coníferas quedan en las plantaciones, la montaña alta y el norte.

  | Región | Llanos | Colinas | Montaña | Cumbres |
  |---|---|---|---|---|
  | Hokkaido | praderas y pastos | bosque mixto (mizunara, abedul, picea) | picea y abeto | alpino (> 1250 m) |
  | Tohoku | praderas y satoyama | bosque mixto, sugi de Akita en manchas | hayedo | coníferas subalpinas, alpino (> 1650 m) |
  | Centro de Honshu | praderas y satoyama; laurisilva en la costa del Pacífico | bosque mixto, sugi y hinoki en manchas | hayedo | coníferas subalpinas, Alpes japoneses (> 2250 m) |
  | Sur (Kinki sur, Shikoku, Kyushu) | laurisilva, satoyama, praderas; subtropical en las costas más meridionales | laurisilva | bosque mixto, hayedo | praderas de altura (Aso, Kuju) |
  | Ryukyu | subtropical | | | |

  Las alturas son reales aproximadas, con un ruido que deforma las fronteras. Además hay praderas en
  manchas grandes de terreno suave, como Kirigamine, Hiruzen o Tokachi.

  Reparto en tierra:

  | Bioma | Tierra |
  |---|---|
  | Bosque mixto | 25 % |
  | Pradera | 18 % |
  | Hayedo | 16 % |
  | Laurisilva | 14 % |
  | Boreal y subalpino | 7 % |
  | Satoyama | 5,5 % |
  | Cedral | 2,4 % |
  | Alpino | 1,6 % |
- **Vegetación** (menos densa para que se pueda cruzar: árboles al 70 %, plantas bajas al 55 %, en
  bosquetes con claros, y una red de **senderos** sin árboles ni rocas, `trailW` en
  `game/JapanFlora.cpp`): 36 capas detalladas (12 de ellas propias de los parajes) en celdas de 64 m (LOD0/LOD1 con cambio por instancia en
  las celdas frontera) y un sistema lejano en celdas de 512 m. El lejano tiene los árboles
  gigantes (cedro milenario de ~48 m, alcanforero de copa de 40 m, gajumaru gigante), visibles a
  3–4 km, y el **SLOD**: siluetas de bosque de 20–40 triángulos, coloreadas por bioma, desde los
  560 m hasta los 5,5 km.
- **Agua**: el mar es una malla polar centrada en la cámara (densa cerca, dispersa lejos). El oleaje lo
  calcula Box3D alrededor del jugador: se mueve al nadar, al caer y con las cajas. Refleja la escena y
  deja ver lo sumergido. Su color se elige por horas en el editor del timecyc (Ctrl+M).
  Cada lago tiene su propia rejilla, con nivel y LOD propios.
- **Terreno**: el quadtree de LOD del motor ya hace de SLOD del terreno (nodos de hasta 16 km).
- **Alpes japoneses** (`ALPS` en `tools/japan_map.py`). Van aparte de las demás cordilleras, con muy
  poca deformación para que no se pierdan los valles que las separan, y con relieve de cresta afilada:
  - Hida (Alpes del Norte): Shirouma, Kashimayari, Yari y Hotaka, con el Tateyama y el Tsurugi al
    oeste del Kurobe, la cresta del Jonen y la meseta de Arimine;
  - Kiso (Alpes Centrales), con el circo de Senjojiki;
  - Akaishi (Alpes del Sur);
  - Yatsugatake, Utsukushigahara y el volcán Norikura.

  Las cimas llegan a 300-500 m de juego. Las cuencas reales quedan abiertas: Matsumoto, Ina,
  Kiso, Takayama, Suwa, Kofu, Nagano y Saku. Cada fondo está a su cota real (Matsumoto 580 m,
  Nagano 350 m, Kofu 270 m, Suwa 760 m...), así que los ríos bajan de una cuenca a otra.
- **Norte más alto y nevado**. En Tohoku y Hokkaido, montañas, volcanes y tierras altas crecen hasta
  un 55 % y el interior se levanta (`north_boost`). La cota de nieve baja 38 m de juego por grado de
  latitud (`TerrainGenerator::material`): los Alpes nevados en su mitad alta, Tohoku desde las colinas y
  Hokkaido casi entero salvo las llanuras de la costa. En el norte la nieve se agarra también a
  laderas más empinadas. Las coníferas (boreal, cedro, monstruos de hielo, alpino) siguen creciendo
  en la nieve; las frondosas no pasan de la nieve a medias.
- **Ríos reales** (`tools/japan_rivers.py`). Cada río se da con su curso real, de la fuente a la
  desembocadura, y con su final: el mar, un lago, otro río o un punto fijo.
  - **Trazado**: entre los puntos del curso, el cauce busca el fondo del valle (camino de coste
    mínimo sobre el relieve). Después se suaviza y meandrea más en los llanos y en los ríos anchos.
  - **Nivel del agua**: siempre baja hacia la desembocadura (mínimo acumulado y suavizado del relieve
    a lo largo del cauce). Los afluentes acaban al nivel del río principal.
  - **Relieve horneado**: el mapa talla el valle (en V en la montaña, vega en el llano; en los Alpes
    las paredes son más empinadas) y pinta el lecho de grava. Si un tramo va por encima de la llanura
    (un afluente que llega al nivel del río principal), el río levanta diques a sus lados. Fuera del
    lecho, la franja del agua se anula donde el terreno queda por debajo: el agua no se queda colgada
    en la ladera. `japan_map.py` imprime cuánto queda cada río sobre el terreno.
  - **Agua**: el nivel del agua del mapa lleva marcada la franja del río (bit 0, nivel válido para
    interpolar) y el cauce (bit 1). Así el motor distingue los ríos de lagos y mar. El agua se recorta
    donde el relieve horneado (bilineal) sube del nivel: el cauce del mapa mide al menos dos texeles y
    la vega queda por encima, así que el agua no inunda la vega ni sale a escalones.
  - **Cauce fino** (`world/Rivers`): el motor talla en tiempo de ejecución el lecho y las orillas
    con las muestras de `assets/world/japan_rivers.bin` (una cada 6 m). Lo hace después de los
    parajes, así que los ríos los cruzan. Los tramos a cota de mar los llena el mar.
  - **Dibujo**: el agua de los ríos es una rejilla de 3,2 km alrededor de la cámara que toma el nivel
    del mapa en cada vértice. Baja con el río, el rizado viaja con la corriente y hay aguas bravas en
    los tramos empinados. Más allá, el terreno tiñe de agua el fondo del cauce.

  Conectan con los lugares del mapa:
  - **Edo**: el Arakawa baja de Chichibu y entra por el norte en el Sumida. Su último tramo, de
    marea, llega a la cota del mar al entrar en la ciudad y lo llena el mar.
  - **Takachiho**: el Gokase llega a la garganta y sale de ella hacia Nobeoka.
  - **Lagos**: el Yodo sale del Biwa y recoge el Katsura de Arashiyama; el Tenryu sale del Suwa y
    corre entre el Kiso y el Akaishi; el Kushiro sale del Kussharo y cruza el humedal; el Kinu baja
    del Chuzenji y de Nikko al Tone; el Agano sale del Inawashiro.
  - **Otros**: el Kinokawa pasa bajo Yoshino; el Azusa baja de Kamikochi a Matsumoto y al Shinano;
    el Kurobe corta los Alpes del Norte; el Mogami cruza la cuenca de Yamagata, al pie del Zao; el
    Sorachi baja de Furano al Ishikari.

Para regenerar el mapa: `python tools/japan_map.py` (unos 9 minutos). También escribe
`docs/mapa_japon_preview.png`.

### Parajes emblemáticos
Sobre el mapa horneado hay una capa de **parajes** (`engine/world/Landmarks`): relieve local
analítico y determinista que el generador de terreno aplica al vuelo (terreno, colisión y
vegetación lo ven igual). Primitivas: terraza (`LmFlatten`), circo glaciar / anfiteatro con
salida (`LmBowl`, con picos y collados en el borde), garganta por una polilínea (`LmChannel`),
estanque (`LmBasin`), dunas costeras con cara de avalancha (`LmDunes`, que además pintan arena) y
lenguas de nieve radiales (`LmSnowStreaks`). `LmCustom` sirve para relieves diseñados a mano:
una caja y una función pura `(punto, altura natural, altura actual) -> altura`. Cada paraje puede tener agua propia (`WaterBody`,
nivel, profundidad y color) y zonas etiquetadas para su vegetación.

`game/JapanLandmarks.cpp` define los siete parajes (todos en el recorrido `F10` y en el mapa `M`):

| Paraje | Relieve y agua | Vegetación y props |
|---|---|---|
| Fuji y shibazakura (Motosu) | lenguas de nieve en el cono, terraza con estanque | cojines de musgo rosa en franjas magenta, rosa, lila y blanco |
| Momiji del Kawaguchiko | orilla norte del lago | bosque denso de arces carmesí, naranja y amarillo, hojas caídas |
| Garganta de Takachiho | meseta de lava cortada por un cañón de 30 m con río esmeralda | cascada Manai, puente de piedra en arco, barcas, helechos y arces en el borde |
| Nachi | anfiteatro de roca con la cascada de ~90 m y su poza | pagoda bermellón de tres pisos, torii, escalinata con faroles, cerezos |
| Daisekirin-zan | meseta de caliza sobre el mar | torres y agujas de caliza, cicas, taro gigante, anillo de pasarelas de madera |
| Circo de Senjojiki | circo glaciar con picos dentados y nieve en las cumbres | matorral alpino de otoño (rojo, naranja, amarillo) y pino rastrero |
| Dunas de Tottori | cordón de dunas sobre la playa | arena sin hierba; pinar negro detrás |

Las cascadas son un velo de dos capas que sigue la trayectoria real del chorro (parábola desde el
borde, pegada a la pared donde la roca sobresale) más gotas y salpicaduras animadas al pie.

### Edo (`game/EdoCity`)
Una ciudad **de juego**, no una reconstrucción: compacta (~0,85 × 0,75 km, un 40 % menos que la
versión anterior), densa y pensada para pasearla. Toma de Edo la estructura (castillo en la meseta, ciudad baja de canales, el río y la
bahía) y la condensa. Se genera al cargar, de forma determinista: un relieve propio (primitiva
`LmCustom` de los parajes), agua propia y miles de piezas instanciadas (casas, almacenes, templos,
puentes, props) agrupadas en celdas de dibujo, con colisión.

**Relieve** (`EdoRelief` en `game/EdoCity.cpp`, una función pura que el terreno llama desde sus hilos):
- **Meseta (*yamanote*)** ondulada alrededor del castillo, cortada por tres valles (*tani*): el de
  Yanaka baja al estanque de Shinobazu, otro sigue hasta la ciudad baja y el tercero abre la
  meseta oeste hacia el mar.
- **Talud** de unos 15 m con cerezos entre la meseta y la ciudad baja, con un borde irregular.
- **Ciudad baja (*shitamachi*)** con lomas suaves (Atago, Matsuchi, Kanda y dos en la orilla este).
  Junto a los canales y el río, las orillas quedan a la cota de los muelles.
- **Costa curva** que sigue la bahía natural: malecón de piedra frente a la ciudad baja, playas con
  pinos, barcas varadas y casas de té al oeste y al este. Ya no hay ninguna dársena rectangular.

**Cuestas y escaleras.** El terreno solo tiene un vértice cada 8 m, así que las escaleras de barrio
se apoyan en una rampa plana y ancha y los peldaños (en tramos más empinados, con rellanos)
quedan siempre por encima. Son Otoko-zaka y Shio-zaka en el talud, la de Atago, las de los dos
valles y la de la loma de Kanda. Kudan-zaka, Ote y Kitazaka son rampas. Las escaleras se dibujan con
`buildStairs` (`game/EdoAssets.cpp`) y llevan colisión propia: planos inclinados y pretiles.

**Edificios en cuesta.** Cada casa se asienta en lo alto de su solar sobre un zócalo de piedra que
baja hasta el suelo, así que las hileras quedan escalonadas.

**Ideas de diseño**
- **Un hito en cada eje**: Surugacho apunta al torreón con el Fuji detrás; Ote-dori sube del canal
  a la puerta del castillo; la calle mayor (11 m) cruza el puente de Nihonbashi; desde el puente de
  Ryōgoku se ve la plaza de los teatros; el farol de la Kaminarimon cierra la calle del puente de Asakusa.
- **Verticalidad**: meseta del castillo (~20 m) → recinto (+5) → honmaru (+20), con una muralla de
  ~24 m desde el foso. El torreón queda al fondo del honmaru. La colina del santuario (+14 sobre la
  meseta) se sube por un túnel de torii o por la cuesta de Kitazaka.
- **El palacio** (residencia imperial desde 1868) remata una **gran escalinata** de granito: 30 m de
  ancho, tres tramos con rellanos y faroles, y muros laterales macizos con pretil. Sube 20 m desde el
  recinto hasta una puerta con remates dorados y el gran salón sobre su podio. Se inspira en las
  películas de samuráis, pero es un diseño propio.
- **Atajos y descubrimientos**: el 40 % de las manzanas tiene un callejón (*roji*) que la cruza,
  con puertas *kido* en los extremos. Dentro hay nagaya, pozos y pequeños santuarios. Hay también
  dojos y bosquecillos sagrados escondidos entre las residencias samurái.
- **Calles con carácter**: retícula irregular y curva (ver más abajo) y fachadas vestidas según el
  barrio: noren de colores y letreros en la propia malla de la tienda; delante, solo lo que se
  apoya en el suelo (letreros de pie, barriles, cubos contra incendios, bancos).
- **Variedad de alturas y materiales**:
  - **Casas**: machiya de una y dos plantas; casa-tienda de tres plantas con mirador (~11 m);
    posada (*hatago*) con balcón corrido; casa de barro ocre (*tsuchikabe*); casa pobre de tablas
    con tejado sujeto por piedras (*itabuki*); casa de té con tejado de paja.
  - **Almacenes**: blancos y negros de tres plantas.
  - **Templos**: salas con tejado de cobre verde y campanarios.
  - **Color**: cada casa lleva su muro, su tejado, su madera y su tela (ver más abajo).

**Trazado compacto y curvo.** `S()`/`S1()` pasan las coordenadas del diseño a metros: el castillo
y su primer anillo al 62 % (el palacio, el torreón y la escalinata no se encogen y necesitan su
recinto), el resto al 42 %. Río (36 m), canales (14 m), calles (8–11 m) y manzanas (paso de 44 a
58 m) se estrechan aparte. Nada es una recta de regla:
- **Río y canales**: el Sumida serpentea (meandros suavizados con Chaikin) y cada canal hace un arco
  con una ondulación (`bendPath`). Muelles, sauces y barcas siguen la curva (`walkPath`).
- **Calles mayores**: Tori, Ote-dori, las de la orilla este y la de Honjo se doblan. Solo Surugacho
  (apunta al torreón y al Fuji) y la subida a la Kaminarimon siguen rectas, porque su gracia es la
  vista. Los **puentes** se colocan donde la calle corta el agua (`crossPaths`), a lo ancho del cauce.
- **Barrios**: cada borde puede seguir la calle mayor, el canal o el río vecino. Las calles
  interiores reparten esa curva y además se doblan en arco (9–18 % del paso). Las hileras de
  fachadas (`frontRowPath`) recorren la curva: cada casa se apoya en la cuerda de su tramo y, si
  choca, se retranquea un poco antes de rendirse.

**Color por partes, sin mallas de más** (`shaders/mesh.vert`). Al registrar cada malla de Edo, el
alfa de cada vértice marca su parte según la textura: enlucido y barro son *muro*, tablas y madera
*madera*, tejas *tejado*, la tela del noren *acento*, y el resto queda *fijo*. Una instancia pintada
(alfa 0xE0–0xEF) lleva en unos pocos bits su elección: el rgb es el color del muro, los 4 bits bajos
del alfa eligen uno de 16 tejados (plata, carbón, vidriado azul o verde, rojo de Sekishu, barro,
cobre, ocre...), y los bits bajos del rgb, una de 8 maderas (ciprés, tostada, bengara, laca negra...)
y una de 8 telas. Cada barrio tiene sus pesos: blancos y negros con tejados de plata en Nihonbashi,
ocres y terracotas con tejas rojas en Kanda, residencias sobrias con vidriados azules en la meseta.
En las partes pintadas la textura cede su color propio y conserva el relieve. Es la misma malla para
toda la calle: cero mallas ni draws de más.

**Tejados curvos de una sola malla** (`roof()` en `game/EdoAssets.cpp`). Cada tejado es una malla
continua de anillos desde el alero hasta la cumbrera. Tiene perfil cóncavo (*sori*) y aleros que
suben en las esquinas (*hane*), y sirve para cuatro aguas, dos aguas o irimoya. El caballete, con los
extremos alzados, se apoya en los dos faldones, y el canto y el sofito siguen el alero curvo. Los
polígonos van donde se ven: anillos más densos junto al alero, que es donde cambia la curva, y
tramos según el tamaño. Una machiya sale con 200–400 triángulos; su LOD conserva la silueta curva
con 48. Ya no hay noren, letreros ni bolas de cedro sueltos atravesando las fachadas.

![Edo compacta](docs/edo_compacta.jpg)

**Solo se modela lo que se ve desde fuera.**
- **Caras enterradas fuera** (`MeshBuilder::buildClosed`, en `engine/render`). `box()`, `cylinder()` con
  tapas y `gable()` registran su cuerpo macizo convexo. Al guardar la malla se quitan:
  - los triángulos que quedan enteros dentro de otro cuerpo de la misma malla: la cara de un pilar
    metida en el muro, dos cajas pegadas cara con cara...;
  - las bases apoyadas en el suelo.

  Si un triángulo solo está medio enterrado, se recorta, pero únicamente cuando el recorte no añade
  polígonos. Después se sueldan los vértices repetidos.
- **Caras que nadie ve, fuera** (`hiddenTris`, en `game/EdoAssets.cpp`). Después de `buildClosed` se
  prueba cada triángulo desde una rejilla de puntos (uno cada ~15 cm) con 160 rayos por su hemisferio.
  Un triángulo se queda si algún rayo sale al aire libre:
  - sale de la caja de la malla sin chocar con nada;
  - o baja hasta medio metro del suelo y desde allí algún rayo horizontal sale (el bajo de un puente o
    el paso de una puerta).

  Si ningún rayo sale, el triángulo se quita. Por ejemplo, el techo de una planta bajo la siguiente,
  la trasera de un noren contra la fachada o la cara de abajo de un dintel pegado al muro. Las
  tarjetas recortadas (hojas, celosías de alfa) no tapan.

  La prueba es cara (≈20 s para todo Edo), así que el resultado se guarda en `cache/edo_vis.bin`, con
  la huella de cada malla como clave. Una malla cambiada se vuelve a probar sola.
  `HZ_EDO_NOVIS=1` la desactiva para comparar, y `HZ_EDO_DUMP` lista lo que se quita en
  `edo_hidden.txt`.
- **Pieles a mano en las casas** (`skin()` y `faceQ()`). Machiya, machiya de tres plantas, posadas y
  almacenes ya no apilan cajas por plantas:
  - la planta baja es una piel de tablas sin suelo que sube hasta el forjado, sin la rendija de
    20 cm que quedaba entre plantas;
  - la planta alta es una piel de enlucido sin suelo ni techo;
  - en los almacenes, el enlucido empieza donde acaba el namako, que lleva su repisa de 4 cm, en vez
    de tener un muro entero escondido detrás del zócalo.

  `skin()` registra igualmente su cuerpo macizo (`MeshBuilder::solidBox`), así que lo que queda
  dentro también se quita.

  Todas las mallas de Edo pasan por esto. De 25.700 triángulos quedan 21.760: se quitan 3.100
  enterrados o apoyados en el suelo y 850 que no se ven. En las casas más repetidas quedan entre
  2 y 9 triángulos invisibles por malla antes de la poda; antes había entre 30 y 60. El rendimiento
  no cambia de forma medible (≈270 FPS en la vista de calle, con y sin poda), porque en Edo el
  límite no está en los vértices. Lo que se gana es que no se dibuja ni se sombrea nada oculto.
- **Escalinatas de un solo perfil** (`buildStairs`). Antes cada peldaño era una caja completa que
  bajaba hasta el suelo. Ahora cada tramo es un diente de sierra de huellas y tabicas. Los costados
  los tapan los muros laterales o las zancas, y estos solo tienen su piel (caras de un lado, sin
  dobles caras). La escalinata del palacio tiene 424 triángulos.
- **Muros de una pieza** (`buildWallRun` y `buildQuayRun`). Antes, tapias, murallas y muelles eran
  trozos de 12 m solapados. Ahora:
  - cada tramo entre dos esquinas o puertas es una pieza continua;
  - en cuesta, la tapia sigue el terreno: la malla solo se corta donde la pendiente cambia
    (perfil simplificado a 25 cm), y un tramo llano o de pendiente uniforme no lleva cortes;
  - los muelles siguen la curva del canal.

  Las tapias de las residencias tienen un 25 % menos de triángulos que con los trozos.
- **Un lote por celda.** Todos los tramos de una celda de dibujo se funden en una sola malla. La
  pintura de cada residencia se hornea en el color de vértice (código 249 en `mesh.vert`), así que
  varias residencias caben en el mismo lote. Quedan 41 lotes en lugar de unos 800 trozos y tramos
  sueltos. Para las sombras horneadas, cada tramo recto sigue aportando su propio volumen.
- **Carga por lotes** (`Renderer::beginMeshBatch` / `endMeshBatch`): las mallas se suben a la GPU una
  sola vez al final, no una vez por malla.

![Escalinata de un solo perfil y tapias de una pieza](docs/edo_mallas.jpg)

**Barrios**

| Barrio | Carácter |
|---|---|
| Castillo | murallas en tres niveles, yagura en las esquinas, Fujimi, palacio, jardines con hierba |
| Ciudad alta (meseta) | residencias samurái con tapias y puertas *nagaya-mon*, dojos, bosquecillos con torii |
| Kanda | artesanos y tintoreros: telas tendidas por encima de los tejados, madera, talleres |
| Nihonbashi | comercio, la plaza del puente (tablón de edictos, puestos), lonja de pescado, calle diagonal |
| Ginza / Kyobashi | tiendas y barrios mixtos con baños públicos |
| Muelles | almacenes *kura* a lo largo del canal, fardos de arroz, barcas |
| Asakusa | templos pequeños con cementerio; Kaminarimon, Nakamise, Hōzōmon, sala principal y pagoda |
| Yanaka | templos con campanario en las laderas del valle que baja al estanque de Shinobazu |
| Meseta oeste | pueblo entre valles y escaleras, con casas de barro y de tablas |
| Ryōgoku | plaza de los teatros (barracas, puestos, kabuki, torre de vigía) frente a la sala de sumo |
| Honjo / Fukagawa | residencias, estanques de madera flotante, santuario de Hachiman con su feria |
| Litoral | malecón curvo con paseo de pinos, faro, embarcaderos, playas con casas de té, jardín de la costa, isla de pescadores, baterías |

**Escala, cuestas y callejones.** Todo el trazado va a escala 0,8 (`kS` en `game/EdoCity.cpp`, y
`EDO_SCALE` en `tools/japan_map.py` para los polígonos del mapa); los edificios conservan su tamaño.
El relieve es más abrupto: el talud de la meseta sube 4 m más en 120 m, las lomas son más altas y
estrechas, y los valles son más hondos. El honmaru queda 26 m por encima del recinto, con la gran
escalinata de cuatro tramos y tres rellanos. Cinco callejones de escaleras (*roji*) trepan el talud
este y tres bajan del talud sur a la playa. Son estrechos (3 m), con muchos tramos cortos y un farol
de poste en cada rellano y en la cima.

**Suelo.** Una máscara RGBA8 a 2 m por texel cubre el círculo de la ciudad
(`Renderer::setGroundMask`, leída en `terrain.frag`):
- r: perfil de los caminos pisados (calles, cuestas, accesos a escaleras y senderos que serpentean
  por lo alto del talud y la colina), con el borde mordido por la hierba, roderas en los anchos y
  cárcavas en las cuestas.
- g: hierba donde no hay casas (taludes, meseta, solares, bordes de calle, orillas).
- b: humedad junto a canales y en la ciudad baja.
- a: semiancho del camino.

`HZ_NO_GROUND_MASK=1` la desactiva para comparar.

**Faroles.** Los de piedra, los *chōchin* y los *tsuji-andon* (cruces, cuestas y escaleras) se
encienden de noche: papel emisivo y luz puntual. El renderer toma las 16 más cercanas a menos de
120 m (`Renderer::addLight`), y se apagan suavemente al salir de la lista.

Todavía no hay peatones: la ciudad se diseña primero vacía.

## Árboles

### Árboles por ramificación (Cosmo Tree Gen) y texturas "foto de PS2"
Toda la vegetación arbórea sale de `game/CosmoTree.h`. Es un port a C++ de
[Cosmo Tree Gen](https://github.com/FrogCosmonaut/cosmo_tree_gen), un generador para Godot 4 de
CosmonautFrog en estilo EZ-Tree, con licencia MIT; el aviso de la licencia va en la cabecera.

- **Tronco:** puede inclinarse con la altura (`lean`), ondular por ruido (`wobble`) y ensancharse en el pie con lóbulos (`flare`). Se pueden poner varios troncos por árbol.
- **Niveles de rama:** cada uno reparte `count` ramas entre `start` y `end` del padre con el ángulo áureo. Cada rama se dobla tramo a tramo por azar (`gnarl`) y por `upForce`: positivo la sube y negativo la hace llorar.
- **Ramas terminales:** prolongan el eje desde la punta.
- **`lengthCurve`:** da la silueta de la copa, por ejemplo cónica.
- **Raíces:** son otro nivel; sirven para los zancos del manglar y los contrafuertes del cedro milenario.
- **Hojas:** tarjetas de ramillete a lo largo de las ramas del último nivel, con inclinación, gravedad y cruce. Sus normales se mezclan hacia el elipsoide de la copa, así que se iluminan como un volumen, y el color lleva oclusión: más oscuras por dentro.
- **LOD1:** dibuja solo los primeros niveles, con tubos de menos lados y una fracción de las tarjetas, agrandadas para conservar la masa de la copa.

Extensiones propias de Horizonte:
- Planos de copa opcionales (`CROWNCARD`/`CONIFERCARD`) como relleno estilo PS2.
- Raíces aéreas de la higuera de Bengala.
- Peso de viento en el alfa del color.

Especies con el generador: abedul, juhyo, higuera de Bengala, manglar, cedro milenario, alcanforero, pino negro, cerezo, arce, bambú, haimatsu, hibisco y matorral alpino.

### Árboles de bosque sobre los fustes de "Beautiful Nature"

Los árboles de los bosques japoneses (`game/ForestTree.h`) parten de los fustes de los pinos que el autor del juego hizo para su mod *Beautiful Nature* de GTA San Andreas.

**Perfiles de fuste**
- `tools/import_bn.py "<carpeta del mod>/gta3"` lee los DFF con `tools/rwfile.py`, un lector propio de RenderWare 3.x.
- De cada pino toma solo el fuste: agrupa los anillos de la corteza por altura y guarda, por anillo, la altura, el centro del eje y el radio, en fracciones de la altura del árbol.
- Los perfiles quedan en `assets/models/bn_trunks.txt`: `sm_fir_scabby`, `sm_fir_scabt`, `veg_largefurs03` y `veg_largefurs06`.
- Exporta también las agujas propias del mod (`bnpine_needles`, `bnpine_rwneedles`) a `assets/textures/bn/`. Las texturas con nombre original de SA no se importan.

**Malla de cada árbol**
- **Fuste:** el perfil se rehace como anillos regulares de 7–8 lados cada 0,6 m. Se le añaden la inclinación, el desplome de la variante y un pie ensanchado en lóbulos, como raíces que asoman.
- **Ramas 3D:** pocas, entre 6 y 9, repartidas con el ángulo áureo. Cada rama nace de una cara del fuste: esa cara se quita y sus cuatro vértices son el primer anillo de la rama, un tubo de 4 lados que se afina, se curva y acaba en punta. Rama y fuste son la misma superficie cerrada; ninguna malla atraviesa a otra.
- **Anillos propios:** alrededor de cada rama el fuste lleva dos anillos, separados lo que mide la cara, para que el arranque sea cuadrado.
- **Viento:** el anillo de arranque usa el peso de viento del fuste, así que la junta no se abre al moverse.
- **Coníferas:** llevan ramilletes curvados a lo largo de cada rama 3D, alternos y hacia delante. Además, ramilletes del fuste en verticilos de 4, como en los pinos del mod, que cierran el cono, y dos de pie en la guía.
- **Frondosas:** el fuste acaba hacia el 55–62 % de la altura y se abre en brazos que suben. Cada brazo lleva racimos de una tarjeta tumbada y dos cruzadas de pie.
- **Iluminación del follaje:** normales de copa y color con oclusión, oscuro dentro y claro en la piel.
- **LOD1:** menos lados y anillos, ramas de menos tramos, y la mitad de las tarjetas, agrandadas.

**Especies y zonas**

| Especie | Fuste del mod | Follaje | Dónde |
|---|---|---|---|
| Ezomatsu (*Picea jezoensis*) | `sm_fir_scabby` | agujas `bnpine_rwneedles` del mod, ramas que caen | boreal y subalpino, escarcha, humedal; en el bosque mixto solo en Hokkaido |
| Todomatsu (*Abies sachalinensis*) | `sm_fir_scabt` | agujas `bnpine_needles`, gris azulado, ramas tendidas | boreal y subalpino, alpino; en el bosque mixto solo en Hokkaido |
| Sugi (*Cryptomeria japonica*) | `veg_largefurs03` | `SUGICARD`: cordones de agujas en espiral | cedrales, Yakushima y Kii, templado bajo |
| Hinoki (*Chamaecyparis obtusa*) | `veg_largefurs06` | `HINOKICARD`: abanicos planos de escamas | cedrales, Aokigahara |
| Buna (*Fagus crenata*) | `sm_fir_scabby` acortado | `CROWNCARD`; amarillo y naranja en otoño | hayedos de Tohoku, otoño, Aokigahara |
| Mizunara (*Quercus crispula*) | `sm_fir_scabt` acortado | `LEAFCARD`; rojizo en otoño | bosque mixto (todo Japón), hayedos, otoño |
| Shii (*Castanopsis sieboldii*) | `veg_largefurs06` acortado | `CROWNCARD` verde oscuro, copa redonda y densa | laurisilva del sur, subtropical |

Cada especie tiene tres variantes, que se reparten su densidad:

| Variante | Altura | Grosor | Desplome de la punta |
|---|---|---|---|
| normal | ×1 | ×1 | 0 |
| alta | ×1,35 | ×1,2 | 3 % de la altura |
| curva | ×1,15 | ×1,55 | 10 % de la altura |

**Gigantes:** en los bosques densos (Aokigahara, Yakushima y Kii, hayedos, cedrales) aparecen ejemplares a escala 1,7–2,4. Usan la variante curva, que tiene el fuste grueso. Se ven hasta 900 m y tienen un colisionador mayor.

**Techo de hojas:** sobre Aokigahara, Yakushima y Kii, y los hayedos, cedrales y laurisilvas cerrados, hay un techo como el de Shadow of the Colossus. Da la ilusión de bosque cerrado sin poner más árboles.
- Son láminas de 21 m a 20 m del suelo, cada 15 m, abombadas y con los bordes caídos.
- Solo tienen la cara de abajo: desde el aire se ve a través de ellas y quedan las copas.
- Fuera de Aokigahara y los cedros milenarios, solo cubren el corazón de las arboledas más densas.
- Llevan la textura `CANOPY`: masa de hojas vista desde abajo, en manchas redondeadas de borde deshilachado y con claros.
- Solo se ponen en terreno casi llano, porque en una ladera la lámina tocaría el suelo.
- Proyectan su sombra precalculada como el resto de la vegetación.

**Texturas del follaje:** `SUGICARD`, `HINOKICARD` y `CANOPY` son recetas de `bake_textures.py`; las agujas son las del mod.
- Las cinco van en el array principal a 64 px.
- También van en `assets/textures/cards_hi.ktx2` a 256 px: las recetas se redibujan a esa resolución y las agujas se leen del PNG del mod.
- El renderer enlaza `cards_hi.ktx2` aparte (binding 11, `render.card_textures`) y `cardSample()` lo usa para esas últimas capas.

La palmera se construye aparte:
- Tronco curvo con anillos.
- 22 frondas plumosas en espiral, las jóvenes de pie y las viejas arqueadas, con perfil en V.
- Faldón de hojas secas.

Presupuesto: LOD0 entre 1000 y 2500 triángulos (los gigantes, hasta 4400) y LOD1 entre 220 y 1200. Variables de entorno útiles:
- `HZ_MESH_STATS=1` lista los triángulos de cada malla.
- `HZ_MESH_DUMP=<carpeta>` vuelca cada malla registrada como `<nombre>.hzmesh` (`u32 nv, u32 ni`, vértices de 36 B, índices) para inspeccionarla fuera del juego.

Las superficies y las hojas de las tarjetas parten de fotos reales, como las de los CD de texturas de la época. Vienen de dos colecciones libres:
- **Pixar One Twenty Eight** (CD de 1993, liberado por Pixar en 2018 con licencia CC BY 4.0, que obliga a citar el crédito).
- **ambientCG** (CC0, dominio público).

`tools/prepare_source_photos.py` reduce las fotos elegidas a 256 px sin romper la repetición y recorta las hojas sueltas. El resultado queda en `assets/source_photos/`, con los créditos en `CREDITS.md`. `bake_textures.py` toma de cada foto el detalle y parte de su variación de color. El color medio y las manchas grandes salen de la capa procedural, así que todas las texturas comparten paleta. Las tarjetas de hoja componen sus racimos con las hojas fotografiadas.

`tools/bake_textures.py` aplica a todas las capas (terreno incluido) lo que hacían las texturas
de PS2 para dar detalle con 128 px y 8 bits: luz rasante y oclusión horneadas a partir del
relieve, grano, manchas de tono de baja frecuencia y verdes apagados. Las tarjetas de follaje son
racimos de hojas pequeñas (5–9 px) con huecos, luz horneada por racimo y hojas a dos tonos. En el
terreno, la mezcla con la roca sigue el relieve de las texturas y deja una línea de sombra en el
contacto.

