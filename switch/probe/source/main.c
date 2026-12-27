#include <stdio.h>
#include <switch.h>

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);

    PadState pad;
    padInitializeDefault(&pad);

    printf("Last Day on Earth — Switch probe\n");
    printf("=================================\n\n");
    printf("Probe build: 0.1.0\n");
    printf("Target APK: 1.55.2 (versionCode 5000024)\n\n");
    printf("This NRO is a diagnostic shell only.\n");
    printf("It does NOT launch the Android game.\n");
    printf("Unity IL2CPP / Android compatibility: not implemented.\n\n");
    printf("Use this build to verify NRO launch and controller input.\n");
    printf("Press + to exit.\n");

    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
            break;
        consoleUpdate(NULL);
    }

    consoleExit(NULL);
    return 0;
}
