// Lissajous.cpp : Defines the entry point for the application.
//

#include "framework.h"
#include "Lissajous.h"
#include <d2d1.h>
#include <math.h>
#include <vector>
#include <cstdlib>
#include <ctime>

// Link Direct2D
#pragma comment(lib, "d2d1")

#define MAX_LOADSTRING 100

// Global Variables:
HINSTANCE hInst;                                // current instance
WCHAR szTitle[MAX_LOADSTRING];                  // The title bar text
WCHAR szWindowClass[MAX_LOADSTRING];            // the main window class name

// Direct2D resources
ID2D1Factory*           g_pFactory = nullptr;
ID2D1HwndRenderTarget*  g_pRenderTarget = nullptr;
ID2D1SolidColorBrush*   g_pBrush = nullptr;

const double PI = 3.14159265358979323846;
double g_phase = 0.0; // animated phase
// Lissajous parameters (frequencies and per-axis phase offsets)
double g_a = 3.0; // frequency x
double g_b = 2.0; // frequency y
double g_phaseX = 0.0; // phase offset for x
double g_phaseY = 0.0; // phase offset for y
// fade state for periodic frequency changes
int g_fadeState = 0; // 0 = none, 1 = fading out, 2 = fading in
int g_fadeTimerMs = 0;
const int g_fadeDurationMs = 3000; // 3 seconds fade out, 3s fade in (slowed by factor 3)
// pending new frequencies/phases set by timer2
double g_new_a = 3.0;
double g_new_b = 2.0;
double g_new_phaseX = 0.0;
double g_new_phaseY = 0.0;

// Forward declarations of functions included in this code module:
ATOM                MyRegisterClass(HINSTANCE hInstance);
BOOL                InitInstance(HINSTANCE, int);
LRESULT CALLBACK    WndProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK    About(HWND, UINT, WPARAM, LPARAM);
HRESULT CreateGraphicsResources(HWND hWnd);
void DiscardGraphicsResources();
void OnRender(HWND hWnd);

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
                     _In_opt_ HINSTANCE hPrevInstance,
                     _In_ LPWSTR    lpCmdLine,
                     _In_ int       nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);

    // Initialize global strings
    LoadStringW(hInstance, IDS_APP_TITLE, szTitle, MAX_LOADSTRING);
    LoadStringW(hInstance, IDC_LISSAJOUS, szWindowClass, MAX_LOADSTRING);
    MyRegisterClass(hInstance);

    // Perform application initialization:
    if (!InitInstance (hInstance, nCmdShow))
    {
        return FALSE;
    }

    // seed RNG for click-generated frequencies
    srand((unsigned)time(NULL));

    HACCEL hAccelTable = LoadAccelerators(hInstance, MAKEINTRESOURCE(IDC_LISSAJOUS));

    MSG msg;

    // Main message loop:
    while (GetMessage(&msg, nullptr, 0, 0))
    {
        if (!TranslateAccelerator(msg.hwnd, hAccelTable, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    return (int) msg.wParam;
}



//
//  FUNCTION: MyRegisterClass()
//
//  PURPOSE: Registers the window class.
//
ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex;

    wcex.cbSize = sizeof(WNDCLASSEX);

    wcex.style          = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc    = WndProc;
    wcex.cbClsExtra     = 0;
    wcex.cbWndExtra     = 0;
    wcex.hInstance      = hInstance;
    wcex.hIcon          = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_LISSAJOUS));
    wcex.hCursor        = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground  = (HBRUSH)(COLOR_WINDOW+1);
    wcex.lpszMenuName   = MAKEINTRESOURCEW(IDC_LISSAJOUS);
    wcex.lpszClassName  = szWindowClass;
    wcex.hIconSm        = LoadIcon(wcex.hInstance, MAKEINTRESOURCE(IDI_SMALL));

    return RegisterClassExW(&wcex);
}

//
//   FUNCTION: InitInstance(HINSTANCE, int)
//
//   PURPOSE: Saves instance handle and creates main window
//
//   COMMENTS:
//
//        In this function, we save the instance handle in a global variable and
//        create and display the main program window.
//
BOOL InitInstance(HINSTANCE hInstance, int nCmdShow)
{
   hInst = hInstance; // Store instance handle in our global variable

   HWND hWnd = CreateWindowW(szWindowClass, szTitle, WS_OVERLAPPEDWINDOW,
      CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, nullptr, nullptr, hInstance, nullptr);

   if (!hWnd)
   {
      return FALSE;
   }

   ShowWindow(hWnd, nCmdShow);
   UpdateWindow(hWnd);

   return TRUE;
}

//
//  FUNCTION: WndProc(HWND, UINT, WPARAM, LPARAM)
//
//  PURPOSE: Processes messages for the main window.
//
//  WM_COMMAND  - process the application menu
//  WM_PAINT    - Paint the main window
//  WM_DESTROY  - post a quit message and return
//
//
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_COMMAND:
        {
            int wmId = LOWORD(wParam);
            // Parse the menu selections:
            switch (wmId)
            {
            case IDM_ABOUT:
                DialogBox(hInst, MAKEINTRESOURCE(IDD_ABOUTBOX), hWnd, About);
                break;
    
      
            case IDM_EXIT:
                DestroyWindow(hWnd);
                break;
            default:
                return DefWindowProc(hWnd, message, wParam, lParam);
            }
        }
        break;
    case WM_CREATE:
        // create graphics resources on demand and start timer for animation
        CreateGraphicsResources(hWnd);
        SetTimer(hWnd, 1, 32, NULL); // ~30 FPS (animation slowed by factor 2)
        // timer id 2: pick new frequencies every 15 seconds
        SetTimer(hWnd, 2, 15000, NULL); // 15000 ms = 15 s
        break;
    case WM_SIZE:
        {
            UINT width = LOWORD(lParam);
            UINT height = HIWORD(lParam);
            if (g_pRenderTarget)
            {
                D2D1_SIZE_U size = D2D1::SizeU(width, height);
                g_pRenderTarget->Resize(size);
            }
        }
        break;
    case WM_PAINT:
        {
            PAINTSTRUCT ps;
            BeginPaint(hWnd, &ps);
            OnRender(hWnd);
            EndPaint(hWnd, &ps);
        }
        break;
    case WM_DESTROY:
        KillTimer(hWnd, 1);
        KillTimer(hWnd, 2);
        DiscardGraphicsResources();
        if (g_pFactory)
        {
            g_pFactory->Release();
            g_pFactory = nullptr;
        }
        PostQuitMessage(0);
        break;
    case WM_TIMER:
        if (wParam == 1)
        {
            // advance phase and request repaint (animation timer)
            g_phase += 0.025; // half speed
            if (g_phase > 2*PI) g_phase -= 2*PI;

            // handle fade timing if active
            if (g_fadeState != 0)
            {
                g_fadeTimerMs += 32;
                if (g_fadeState == 1 && g_fadeTimerMs >= g_fadeDurationMs)
                {
                    // complete fade-out: apply new frequencies and start fade-in
                    g_a = g_new_a;
                    g_b = g_new_b;
                    g_phaseX = g_new_phaseX;
                    g_phaseY = g_new_phaseY;
                    g_fadeState = 2;
                    g_fadeTimerMs = 0;
                }
                else if (g_fadeState == 2 && g_fadeTimerMs >= g_fadeDurationMs)
                {
                    // fade-in complete
                    g_fadeState = 0;
                    g_fadeTimerMs = 0;
                }
            }

            InvalidateRect(hWnd, NULL, FALSE);
        }
        else if (wParam == 2)
        {
            // start fade-out sequence and choose pending frequencies
            g_new_a = 1.0 + (rand() % 5);
            g_new_b = 1.0 + (rand() % 5);
            g_new_phaseX = ((double)rand() / RAND_MAX) * 2.0 * PI;
            g_new_phaseY = ((double)rand() / RAND_MAX) * 2.0 * PI;
            g_fadeState = 1; // start fade-out
            g_fadeTimerMs = 0;
        }
        break;
    default:
        return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}

// Message handler for about box.
INT_PTR CALLBACK About(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER(lParam);
    switch (message)
    {
    case WM_INITDIALOG:
        return (INT_PTR)TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hDlg, LOWORD(wParam));
            return (INT_PTR)TRUE;
        }
        break;
    }
    return (INT_PTR)FALSE;
}

// Direct2D helper implementations
HRESULT CreateGraphicsResources(HWND hWnd)
{
    if (g_pRenderTarget)
        return S_OK;

    HRESULT hr = S_OK;

    if (!g_pFactory)
    {
        hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_pFactory);
        if (FAILED(hr)) return hr;
    }

    RECT rc;
    GetClientRect(hWnd, &rc);
    D2D1_SIZE_U size = D2D1::SizeU(rc.right - rc.left, rc.bottom - rc.top);

    hr = g_pFactory->CreateHwndRenderTarget(
        D2D1::RenderTargetProperties(),
        D2D1::HwndRenderTargetProperties(hWnd, size),
        &g_pRenderTarget);

    if (SUCCEEDED(hr))
    {
        hr = g_pRenderTarget->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::Black), &g_pBrush);
    }

    return hr;
}

void DiscardGraphicsResources()
{
    if (g_pBrush) { g_pBrush->Release(); g_pBrush = nullptr; }
    if (g_pRenderTarget) { g_pRenderTarget->Release(); g_pRenderTarget = nullptr; }
}

void OnRender(HWND hWnd)
{
    HRESULT hr = CreateGraphicsResources(hWnd);
    if (FAILED(hr) || !g_pRenderTarget)
        return;

    g_pRenderTarget->BeginDraw();

    // clear background
    g_pRenderTarget->Clear(D2D1::ColorF(D2D1::ColorF::White));

    RECT rc;
    GetClientRect(hWnd, &rc);
    float w = (float)(rc.right - rc.left);
    float h = (float)(rc.bottom - rc.top);

    // parameters for Lissajous
    // Use 80% of client area for full width/height of figure, centered
    double A = 0.4 * w; // amplitude x (half of 80% width)
    double B = 0.4 * h; // amplitude y (half of 80% height)
    double a = g_a; // freq x
    double b = g_b; // freq y
    double delta = g_phase; // global phase

    const int STEPS = 2000;

    // compute points and z shading values
    std::vector<D2D1_POINT_2F> pts;
    std::vector<float> zs;
    pts.reserve(STEPS + 1);
    zs.reserve(STEPS + 1);

    for (int i = 0; i <= STEPS; ++i)
    {
        double t = (double)i / (double)STEPS * 2.0 * PI;
        double x = A * cos(a * t + delta + g_phaseX) + w/2.0;
        double y = B * sin(b * t + g_phaseY) + h/2.0;
        // z axis simulated by another sinusoid to create depth shading; incorporate both phases
        double z = 0.5 * (1.0 + sin(2.0 * t + delta + 0.5*(g_phaseX+g_phaseY))); // range 0..1
        pts.push_back(D2D1::Point2F((FLOAT)x, (FLOAT)y));
        zs.push_back((float)z);
    }

    // ensure brush exists
    if (!g_pBrush)
    {
        g_pRenderTarget->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::Black), &g_pBrush);
    }

    // draw line segments with z-based shading
    // compute overall opacity based on fade state
    float opacity = 1.0f;
    if (g_fadeState == 1)
    {
        float t = (float)g_fadeTimerMs / (float)g_fadeDurationMs;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        opacity = 1.0f - t; // fading out
    }
    else if (g_fadeState == 2)
    {
        float t = (float)g_fadeTimerMs / (float)g_fadeDurationMs;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        opacity = t; // fading in
    }

    for (int i = 1; i <= STEPS; ++i)
    {
        float z = (zs[i] + zs[i-1]) * 0.5f; // average z for segment
        // map z to brightness (darker when farther)
        float brightness = 0.2f + 0.8f * z; // 0.2..1.0
        // color tint: use bluish hue modulated by brightness to hint depth
        D2D1_COLOR_F col = D2D1::ColorF(brightness * 0.2f, brightness * 0.4f, brightness, opacity);
        g_pBrush->SetColor(col);

        float stroke = 1.0f + 2.0f * z; // vary stroke with z
        g_pRenderTarget->DrawLine(pts[i-1], pts[i], g_pBrush, stroke);
    }

    g_pRenderTarget->EndDraw();
}
