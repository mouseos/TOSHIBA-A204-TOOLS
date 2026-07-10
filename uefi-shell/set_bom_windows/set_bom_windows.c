#include <efi.h>
#include <efilib.h>

/* Setup variable GUID - from IFR VarStore 0x1 */
static EFI_GUID SetupGuid = { 0xEC87D643, 0xEBA4, 0x4BB5, {0xA1, 0xE5, 0x3F, 0x3E, 0x36, 0xB2, 0x0D, 0xA9} };

/* BomSelectConfiguration GUID - need to find */
static EFI_GUID BomSelGuid = { 0xEC87D643, 0xEBA4, 0x4BB5, {0xA1, 0xE5, 0x3F, 0x3E, 0x36, 0xB2, 0x0D, 0xA9} };

EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable)
{
    EFI_STATUS s;
    UINTN Size;
    UINT8 SetupData[512];
    EFI_INPUT_KEY Key;
    UINTN i;

    InitializeLib(ImageHandle, SystemTable);
    Print(L"=== BOM Windows Setter ===\n\n");

    /* Read current Setup variable */
    Size = sizeof(SetupData);
    s = uefi_call_wrapper(RT->GetVariable, 5,
        L"Setup", &SetupGuid,
        NULL, &Size, SetupData);

    if (EFI_ERROR(s)) {
        Print(L"Cannot read Setup: %r (size=%d)\n", s, Size);
        /* Try with larger buffer */
        goto wait;
    }

    Print(L"Setup variable: %d bytes\n", Size);
    Print(L"  BOM Selection Switch (0xF2): 0x%02x\n", SetupData[0xF2]);
    Print(L"  OS/BOM Selection (0xF1):     0x%02x\n", SetupData[0xF1]);
    Print(L"  BOM Select Valid (0xF0):     0x%02x\n", SetupData[0xF0]);
    Print(L"  Pre-OS/BOM (0xF9):           0x%02x\n", SetupData[0xF9]);
    Print(L"  eMMC WP (0xEE):              0x%02x\n", SetupData[0xEE]);

    Print(L"\nCurrent BOM=0x%02x (%s)\n",
        SetupData[0xF2],
        SetupData[0xF2] == 0x03 ? L"WINDOWS/BOM3.0" :
        SetupData[0xF2] == 0x02 ? L"WINDOWS/BOM3.1" :
        SetupData[0xF2] == 0x06 ? L"ANDROID/BOM2.1" :
        SetupData[0xF2] == 0x07 ? L"ANDROID/BOM2.0" : L"OTHER");

    Print(L"\nSet BOM to WINDOWS (0x03)? ENTER=yes, other=abort\n");
    uefi_call_wrapper(ST->ConIn->Reset, 2, ST->ConIn, FALSE);
    uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &i);
    uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
    if (Key.UnicodeChar != 0x000D) { Print(L"Aborted\n"); goto wait; }

    /* Set BOM to Windows */
    SetupData[0xF2] = 0x03;  /* BOM Selection Switch = WINDOWS/BOM3.0 */
    SetupData[0xF1] = 0x00;  /* OS/BOM Selection */
    SetupData[0xF0] = 0x01;  /* BOM Select Valid */
    SetupData[0xF9] = 0x00;  /* Pre-OS/BOM Selection */
    SetupData[0xEE] = 0x00;  /* eMMC WP = disabled */

    s = uefi_call_wrapper(RT->SetVariable, 5,
        L"Setup", &SetupGuid,
        EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS,
        Size, SetupData);

    if (EFI_ERROR(s)) {
        Print(L"SetVariable FAILED: %r\n", s);
    } else {
        Print(L"\nBOM set to WINDOWS (0x03)!\n");

        /* Verify */
        Size = sizeof(SetupData);
        s = uefi_call_wrapper(RT->GetVariable, 5,
            L"Setup", &SetupGuid,
            NULL, &Size, SetupData);
        if (!EFI_ERROR(s)) {
            Print(L"Verify: BOM=0x%02x WP=0x%02x\n", SetupData[0xF2], SetupData[0xEE]);
        }
        Print(L"\nReboot to apply.\n");
    }

wait:
    Print(L"\nPress any key\n");
    uefi_call_wrapper(ST->ConIn->Reset, 2, ST->ConIn, FALSE);
    uefi_call_wrapper(BS->WaitForEvent, 3, 1, &ST->ConIn->WaitForKey, &i);
    uefi_call_wrapper(ST->ConIn->ReadKeyStroke, 2, ST->ConIn, &Key);
    return EFI_SUCCESS;
}
