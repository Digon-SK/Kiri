// ---------------------------------------------------------------------------
// Kiri: juego de accion y aventura en mundo abierto sobre Angelical Engine.
// ---------------------------------------------------------------------------
#include "SamuraiGame.h"

int main(int argc, char** argv) {
    hz::Engine engine;
    game::SamuraiGame game;
    return engine.run(game, argc, argv);
}
