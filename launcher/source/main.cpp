#include <switch.h>
#include <arriba.h>

#include "ui.hpp"

int main(int, char*[]) {
  romfsInit();
  socketInitializeDefault();
  fsInitialize();
  fsdevMountSdmc();

  Arriba::init();
  RunUi();
  Arriba::exit();

  fsdevUnmountAll();
  fsExit();
  socketExit();
  romfsExit();
  return 0;
}
