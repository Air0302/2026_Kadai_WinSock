#include <stdio.h>
#include "CNetwork.h"
#include <d3d10.h>
#include <d3dx10.h>
#include "resource.h"

#pragma comment(lib, "d3d10.lib")
#pragma comment(lib, "d3dx10.lib")

#define WINDOW_WIDTH 800
#define WINDOW_HEIGHT 600
#define SAFE_RELEASE(p) { if(p) { (p)->Release(); (p) = NULL; } }
#define STAGE_CONNECTING 1
#define STAGE_PLAYING 2

struct OTHELLO_PACKET_DATA
{
    int cursorX;
    int cursorY;
    int dummyState;
};

CNETWORK Net;
BOOL g_boConnected = FALSE;
INT g_Stage = STAGE_CONNECTING;

IDXGISwapChain*         g_pSwapChain = NULL;
ID3D10Device*           g_pd3dDevice = NULL;
ID3D10RenderTargetView* g_pRenderTargetView = NULL;
ID3DX10Font*            g_pFont = NULL;

OTHELLO_PACKET_DATA g_MyData = { 0, 0, 0 };
OTHELLO_PACKET_DATA g_OpponentData = { 0, 0, 0 };

LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
VOID GameLoop();
HRESULT InitD3d(HWND);
HRESULT Connect();
VOID Render();
VOID RenderString(LPSTR, INT, INT);
VOID FreeDx();

INT WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrevInst, LPSTR szStr, INT iCmdShow)
{
    HWND hWnd = NULL;
    MSG msg;
    static char szAppName[] = "Winsock Othello Base (D3D10)";
    WNDCLASSEX wndclass;

    wndclass.cbSize = sizeof(wndclass);
    wndclass.style = CS_HREDRAW | CS_VREDRAW;
    wndclass.lpfnWndProc = WndProc;
    wndclass.cbClsExtra = 0;
    wndclass.cbWndExtra = 0;
    wndclass.hInstance = hInst;
    wndclass.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wndclass.hCursor = LoadCursor(NULL, IDC_ARROW);
    wndclass.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wndclass.lpszMenuName = NULL;
    wndclass.lpszClassName = szAppName;
    wndclass.hIconSm = LoadIcon(NULL, IDI_APPLICATION);

    RegisterClassEx(&wndclass);

    hWnd = CreateWindow(szAppName, szAppName, WS_OVERLAPPEDWINDOW,
        0, 0, WINDOW_WIDTH, WINDOW_HEIGHT, NULL, NULL, hInst, NULL);

    ShowWindow(hWnd, iCmdShow);
    UpdateWindow(hWnd);

    if (FAILED(InitD3d(hWnd)))
    {
        MessageBox(0, "Failed to initialize Direct3D 10", "", MB_OK);
        return 0;
    }

    if (FAILED(Net.Init(hWnd)))
    {
        MessageBox(0, "Failed to initialize Network class", "", MB_OK);
        return 0;
    }

    ZeroMemory(&msg, sizeof(msg));
    while (msg.message != WM_QUIT)
    {
        if (PeekMessage(&msg, NULL, 0U, 0U, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        else
        {
            GameLoop();
        }
    }

    FreeDx();

    return (INT)msg.wParam;
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT iMsg, WPARAM wParam, LPARAM lParam)
{
    switch (iMsg)
    {
    case WM_DESTROY:
        PostQuitMessage(0);
        break;
    case WM_KEYDOWN:
        switch ((CHAR)wParam)
        {
        case VK_ESCAPE:
            PostQuitMessage(0);
            break;
        case VK_LEFT:
            g_MyData.cursorX -= 10;
            break;
        case VK_RIGHT:
            g_MyData.cursorX += 10;
            break;
        case VK_UP:
            g_MyData.cursorY -= 10;
            break;
        case VK_DOWN:
            g_MyData.cursorY += 10;
            break;
        }
        break;
    }
    return DefWindowProc(hWnd, iMsg, wParam, lParam);
}

VOID GameLoop()
{
    switch (g_Stage)
    {
    case STAGE_CONNECTING:
        if (FAILED(Connect()))
        {
            PostQuitMessage(0);
        }
        break;
    case STAGE_PLAYING:
        Render();
        break;
    }
}

HRESULT InitD3d(HWND hWnd)
{
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount = 1;
    sd.BufferDesc.Width = WINDOW_WIDTH;
    sd.BufferDesc.Height = WINDOW_HEIGHT;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;

    HRESULT hr = D3D10CreateDeviceAndSwapChain(
        NULL,
        D3D10_DRIVER_TYPE_HARDWARE,
        NULL,
        0,
        D3D10_SDK_VERSION,
        &sd,
        &g_pSwapChain,
        &g_pd3dDevice
    );

    if (FAILED(hr))
    {
        hr = D3D10CreateDeviceAndSwapChain(
            NULL,
            D3D10_DRIVER_TYPE_REFERENCE,
            NULL,
            0,
            D3D10_SDK_VERSION,
            &sd,
            &g_pSwapChain,
            &g_pd3dDevice
        );
        if (FAILED(hr))
        {
            MessageBox(0, "Failed to create Direct3D 10 device", NULL, MB_OK);
            return E_FAIL;
        }
    }

    ID3D10Texture2D* pBackBuffer = NULL;
    hr = g_pSwapChain->GetBuffer(0, __uuidof(ID3D10Texture2D), (LPVOID*)&pBackBuffer);
    if (FAILED(hr)) return E_FAIL;

    hr = g_pd3dDevice->CreateRenderTargetView(pBackBuffer, NULL, &g_pRenderTargetView);
    pBackBuffer->Release();
    if (FAILED(hr)) return E_FAIL;

    g_pd3dDevice->OMSetRenderTargets(1, &g_pRenderTargetView, NULL);

    D3D10_VIEWPORT vp;
    vp.Width = WINDOW_WIDTH;
    vp.Height = WINDOW_HEIGHT;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    vp.TopLeftX = 0;
    vp.TopLeftY = 0;
    g_pd3dDevice->RSSetViewports(1, &vp);

    hr = D3DX10CreateFont(
        g_pd3dDevice,
        20, 0,
        FW_REGULAR,
        1,
        FALSE,
        DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,
        PROOF_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE,
        "MS Gothic",
        &g_pFont
    );
    if (FAILED(hr)) return E_FAIL;

    return S_OK;
}

HRESULT Connect()
{
    if (!g_boConnected)
    {
        g_boConnected = TRUE;
        if (Net.m_boHosting)
        {
            if (FAILED(Net.DoAction(HOST_SESSION, L"OthelloGame", NULL)))
            {
                MessageBox(0, "Failed to start hosting", "Error", MB_OK);
                return E_FAIL;
            }
        }
        else
        {
            if (FAILED(Net.DoAction(CONNECT_SESSION, L"OthelloGame", NULL)))
            {
                MessageBox(0, "Failed to connect to host", "Error", MB_OK);
                return E_FAIL;
            }
        }
    }

    BYTE bPlayer = 0;
    Net.QueryNetPlayerAmt(&bPlayer);

    float clearColor[] = { 0.1f, 0.2f, 0.3f, 1.0f };
    g_pd3dDevice->ClearRenderTargetView(g_pRenderTargetView, clearColor);

    char szStr[MAX_PATH + 1];
    if (bPlayer < 2)
    {
        sprintf(szStr, "Players connected: %d\nWaiting for another player...", bPlayer);
        RenderString(szStr, WINDOW_WIDTH / 2 - 200, WINDOW_HEIGHT / 2 - 40);
    }
    else
    {
        g_Stage = STAGE_PLAYING;
    }

    g_pSwapChain->Present(0, 0);
    return S_OK;
}

VOID Render()
{
    Net.DoAction(RECIEVE_BINARYDATA, &g_OpponentData, sizeof(OTHELLO_PACKET_DATA));
    Net.DoAction(SEND_BINARYDATA, &g_MyData, sizeof(OTHELLO_PACKET_DATA));

    float clearColor[] = { 0.15f, 0.45f, 0.15f, 1.0f };
    g_pd3dDevice->ClearRenderTargetView(g_pRenderTargetView, clearColor);

    char szStr[512];
    sprintf(szStr, "Winsock Othello Base (D3D10 Mode)\n\nMy Pos      : X=%d, Y=%d\nOpponent Pos: X=%d, Y=%d\n\n[Arrow Keys] to Move your Pos and sync with partner.",
        g_MyData.cursorX, g_MyData.cursorY, g_OpponentData.cursorX, g_OpponentData.cursorY);
    RenderString(szStr, 50, 50);

    g_pSwapChain->Present(0, 0);
}

VOID RenderString(LPSTR szStr, INT iX, INT iY)
{
    RECT rect = { iX, iY, WINDOW_WIDTH, WINDOW_HEIGHT };
    g_pFont->DrawTextA(NULL, szStr, -1, &rect, DT_LEFT | DT_NOCLIP, D3DXCOLOR(1.0f, 1.0f, 1.0f, 1.0f));
}

VOID FreeDx()
{
    SAFE_RELEASE(g_pFont);
    SAFE_RELEASE(g_pRenderTargetView);
    SAFE_RELEASE(g_pSwapChain);
    SAFE_RELEASE(g_pd3dDevice);
}