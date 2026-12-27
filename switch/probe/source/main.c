#include <stdio.h>
#include <switch.h>

#define APK_PATH "sdmc:/LDOE/.apk"

static void inspect_apk_slot(void)
{
    Result rc = fsdevMountSdmc();
    if (R_FAILED(rc)) {
        printf("SD mount: failed (0x%08X)\n", (unsigned int)rc);
        return;
    }

    FILE *apk = fopen(APK_PATH, "rb");
    if (apk == NULL) {
        printf("APK on SD: not found\n");
        printf("Expected: %s\n", APK_PATH);
        return;
    }

    unsigned char signature[4] = {0};
    size_t signature_size = fread(signature, 1, sizeof(signature), apk);
    int seek_ok = fseek(apk, 0, SEEK_END) == 0;
    long file_size = seek_ok ? ftell(apk) : -1;
    fclose(apk);

    printf("APK on SD: found\n");
    printf("APK bytes: %ld\n", file_size);
    printf("ZIP signature: %s\n",
           signature_size >= 2 && signature[0] == 'P' && signature[1] == 'K'
               ? "present"
               : "invalid");
    printf("Path: %s\n", APK_PATH);
}

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);

    PadState pad;
    padInitializeDefault(&pad);

    printf("Last Day on Earth - Switch probe\n");
    printf("=================================\n\n");
    printf("Probe build: 0.2.0\n");
    printf("Target APK: 1.55.2 (versionCode 5000024)\n\n");
    inspect_apk_slot();
    printf("\nThis is still a diagnostic shell.\n");
    printf("It does NOT launch the Android game.\n");
    printf("Unity/Android compatibility: not implemented.\n\n");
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
