#include <windows.h>
#include <dwmapi.h>
#include <stdint.h>
int32_t bf_bitmap(const char *,size_t,BYTE *,size_t,int32_t);

static BOOL CALLBACK apply_icon(HWND window, LPARAM icon) {
    WCHAR name[64];
    if (!GetClassNameW(window,name,64) || lstrcmpW(name,L"BloodUiWindowClass")) return TRUE;
    HICON smallIcon=LoadImageW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(1),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    SendMessageW(window,WM_SETICON,ICON_SMALL,smallIcon?(LPARAM)smallIcon:icon);
    SendMessageW(window,WM_SETICON,ICON_BIG,icon);
    COLORREF header=RGB(0x14,0x14,0x16);
    DwmSetWindowAttribute(window,DWMWA_CAPTION_COLOR,&header,sizeof(header));
    return FALSE;
}

// One process-lifetime icon for the task switcher.
void bf_icon(void) {
    static HICON icon;
    if (!icon) icon=LoadImageW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(1),IMAGE_ICON,32,32,LR_SHARED);
    if (!icon) {
        BYTE pixels[32*32*4], mask[32*4]={0};
        if (!bf_bitmap(NULL,0,pixels,sizeof(pixels),32)) return;
        for (size_t i=0;i<sizeof(pixels);i+=4) {
            BYTE r=pixels[i];
            pixels[i]=pixels[i+2];
            pixels[i+2]=r;
            if (r<18 && pixels[i]<18 && pixels[i+1]<18) memset(pixels+i,0,4);
        }
        icon=CreateIcon(GetModuleHandleW(NULL),32,32,1,32,mask,pixels);
    }
    if (icon) EnumThreadWindows(GetCurrentThreadId(),apply_icon,(LPARAM)icon);
}
