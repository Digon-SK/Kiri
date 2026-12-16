# Guía de texturas del terreno

Las texturas del terreno se rehacen a partir de un estudio de juegos de PS2 y principios de PS3:

- ICO y Shadow of the Colossus;
- GTA San Andreas, Red Dead Redemption y GTA V;
- Final Fantasy X;
- Gran Turismo 3 y 4;
- Mortal Kombat: Deadly Alliance.

De esos juegos se toman solo principios. Ningún píxel suyo entra en el juego: todo se dibuja en
`tools/bake_textures.py`, con grano de las fotos CC0 de `assets/source_photos`.

## Principios comunes

1. **Rasgos de escala media que se leen.** Una textura de 128 px debe mostrar 3–8 formas claras:
   manchas, placas, vetas o matas. El ruido fino casi no se ve. Cuando la cámara se aleja, quedan
   las formas, no un gris uniforme.
2. **Pocos tonos y bien separados.** Cada material tiene una paleta de 3–5 tonos: sombra, medio,
   luz y, a veces, un acento (liquen, flor u óxido). El contraste está entre las manchas, no
   píxel a píxel.
3. **Luz horneada.** La luz viene de arriba a la izquierda, como en las fotos de la época: cada
   piedra o mata tiene su cara clara y su sombra.
4. **Pincelada y no fotografía.** La hierba se pinta con trazos y matas. La tierra lleva manchas
   oscuras de borde irregular. La roca lleva vetas que fluyen o facetas.
5. **Sucio y desigual (ICO).** Mugre en las juntas, verdín y churretones, mediante los pases
   `weather` y `macroGrime`.

## Material por material

| Material | Referencia | Rasgos que se recrean |
|---|---|---|
| Hierba templada | FFX, praderas pintadas | Zonas de sol amarillo verdosas, matas medias y sombras verde azulado; trazos cortos |
| Pradera lisa | San Andreas, ICO | Verde casi plano con manchas amplias |
| Hierba seca / susuki | — | Paja dorada peinada en una dirección, huecos oscuros |
| Tierra y caminos | FFX, GT4 | Tierra ocre clara, manchas pardas de borde roto, guijarros oscuros sueltos |
| Granito con musgo | GT3 | Roca gris con remolinos claros y oscuros, vetas oscuras que siguen el flujo, liquen verde azulado en las zonas hundidas |
| Roca en facetas (basalto) | RDR | Bloques angulosos, cada faceta de un tono, aristas oscuras |
| Estratos | GT4 (cañón), San Andreas | Capas de grosor irregular, líneas finas oscuras |
| Nieve | RDR | Blanco casi puro, ondulaciones suaves gris azuladas, tierra que asoma en manchas |
| Musgo (koke) | Jardines de musgo, FFX | Cojines redondeados aterciopelados, luz arriba y borde oscuro |

## El Japón «monolítico»

Japón como mito y no como documental: los lugares comunes que cualquiera reconoce.

- **Cedros:** suelo de agujas pardas con musgo.
- **Bambú:** hojarasca larga y pálida.
- **Otoño:** alfombra de hojas de arce rojas, naranjas y amarillas.
- **Cerezos:** hierba con pétalos rosas a la deriva.
- **Volcán:** arena negra con escoria rojiza.
- **Jardines de musgo y granito con liquen.**
- **Montaña nevada.**

Cada bioma tiene su suelo propio, y las variantes se reparten en manchas por el mundo.
