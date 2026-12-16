# Fotos de origen de las texturas

Reducidas a 256 px con `tools/prepare_source_photos.py`; `tools/bake_textures.py` las baja a 128 px, les cambia el color a la paleta de cada capa y las cuantiza a 256 colores.

- **Pixar One Twenty Eight** (1993, liberada en 2018) por Pixar Animation Studios, autor Dylan Sisson, actualizada por Leif Pedersen. Licencia [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). https://renderman.pixar.com/pixar-one-twenty-eight - usadas: Lawn_grass, Brown_dirt, Dirt_and_gravel, Beach_sand, Shale_rock, Stucco, Ivy, Peetmoss, Standard_red, Red_gravel, Rough_cut_redwood (modificadas).
- **ambientCG** (https://ambientcg.com), licencia CC0 1.0 (dominio publico): Grass004, Ground037, Rock030, Snow015, Rock035, ScatteredLeaves009, Moss002, Ground054, Bark001, LeafSet009, LeafSet026; y DaySkyHDRI057B (sky_day.jpg, hemisferio superior de la version TONEMAPPED: de ella solo se toma la forma de las nubes, ver tools/bake_sky.py).
