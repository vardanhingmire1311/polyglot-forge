int forge_gui_main(int argc, char** argv);

int main(int argc, char** argv) {
    return forge_gui_main(argc, argv);
}

#ifdef _WIN32
#include <windows.h>
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return forge_gui_main(__argc, __argv);
}
#endif
