#include "Pop3Platform_Win32.h"
#include "Pop3Input.h"
#include "Pop3App.h"
#include "Pop3Debug.h"
#include "Pop3Screen.h"
#include "SDL.h"

#define GET_X_LPARAM(lp)                        ((int)(short)LOWORD(lp))
#define GET_Y_LPARAM(lp)                        ((int)(short)HIWORD(lp))

eastl::array<bool, MAX_KEYS> Pop3Input::_keysDwn = {};
UBYTE                      Pop3Input::_flags = 0;
bool                       Pop3Input::_waiting = false;
bool                       Pop3Input::_textMode = false;
bool                       Pop3Input::_firstChar = false;
bool                       Pop3Input::_waitingKey = false;
bool                       Pop3Input::_UseWindowsMessages = false;
int                        Pop3Input::_mouseSensitivityPct = 100;
int                        Pop3Input::_rawRemainderX = 0;
int                        Pop3Input::_rawRemainderY = 0;
char                       Pop3Input::_waitChar = 0;
Pop3Point                  Pop3Input::_mousePos;
Pop3InputKey               Pop3Input::_waitKey = LB_KEY_NONE;
Pop3InputGameData          Pop3Input::_ptrs;
Pop3MouseWheel             Pop3Input::_mouseWheel = { 0.0f, 0.0f };

// Pending lead byte of a DBCS character typed as two WM_CHAR messages.
static unsigned char s_ansiLead = 0;

enum key_flags
{
    SHIFT = SHIFT_FLAG,
    CONTROL = CONTROL_FLAG,
    ALT = ALT_FLAG,
};

bool Pop3Input::init(const Pop3InputGameData & data)
{
    _ptrs = data;
#if POP3_BUILD_USE_SDL2
    SDL_SetRelativeMouseMode(SDL_TRUE);
#else
    RAWINPUTDEVICE ri[2] = {};

    // Mouse. dwFlags stays 0: legacy mouse messages must remain
    // enabled so promoted touch/pen input keeps working.
    ri[0].usUsagePage = 0x01;
    ri[0].usUsage = 0x02;

    // Keyboard.
    ri[1].usUsagePage = 0x01;
    ri[1].usUsage = 0x06;
    ri[1].dwFlags = 0;//RIDEV_NOLEGACY; 

                      // Do not use RIDEV_NOLEGACY, this will block WM_CHAR
                      // and make it hard to process chat.

    if (RegisterRawInputDevices(ri, 2, sizeof(ri[0])) == FALSE)
        return false; // :(

                      // Hide the Windows cursor.
    ShowCursor(false);
#endif
    return true;
}

void Pop3Input::setDispatchTable(const Pop3InputDispatchTable & data)
{
    _ptrs.PDT = &data;
}

void Pop3Input::setDispatchTable(const Pop3InputDispatchTable * data)
{
    _ptrs.PDT = data;
}

const Pop3InputDispatchTable * Pop3Input::getDispatchTable()
{
    if (_ptrs.PDT)
    {
        return _ptrs.PDT;
    }
    return nullptr;
}

bool Pop3Input::IS_KEY_DOWN(const Pop3InputKey& key)
{
    return _keysDwn[key];
}

bool Pop3Input::IS_KEY_UP(const Pop3InputKey& key)
{
    return !IS_KEY_DOWN(key);
}

void Pop3Input::setKeyDownState(const Pop3InputKey & key, const bool & b)
{
    _keysDwn[key] = b;
}

void Pop3Input::resetKeys()
{
    s_ansiLead = 0;   // a half-typed DBCS character must not pair with the next focus's first byte
    if (_ptrs.PDT)
    {
        if (_ptrs.PDT->OnKeyChange)
        {
            for (int key = 0; key < MAX_KEYS; key++)
                if (_keysDwn[key])
                {
                    _ptrs.PDT->OnKeyChange(static_cast<Pop3InputKey>(key), false, nullptr);
                    _keysDwn[key] = false;
                }
        }
        else
            _keysDwn.fill(false);
        _flags = 0;
    }
}

const UBYTE & Pop3Input::getFlags()
{
    return _flags;
}

Pop3Point * Pop3Input::getMouseXY()
{
    return &_mousePos;
}

void Pop3Input::setMouseSensitivityPercent(int percent)
{
    if (percent < 10)
        percent = 10;
    else if (percent > 1000)
        percent = 1000;
    if (percent != _mouseSensitivityPct)
    {
        _mouseSensitivityPct = percent;
        _rawRemainderX = 0;
        _rawRemainderY = 0;
    }
}

int Pop3Input::getMouseSensitivityPercent()
{
    return _mouseSensitivityPct;
}

void Pop3Input::setMousePointer(const Pop3Point *pos)
{
    _mousePos.X = pos->X;
    _mousePos.Y = pos->Y;
}

char Pop3Input::waitForKeyChar()
{
    _waiting = true;
    EnterTextMode();
    while (_waiting)
    {
        Pop3App::ProcessWindowsMessages();
        Sleep(1); // Just wait.
    }
    ExitTextMode();
    return _waitChar;
}

Pop3InputKey Pop3Input::waitForKeyLbKey()
{
    _waitingKey = true;
    while (_waitingKey)
    {
        Pop3App::ProcessWindowsMessages();
        Sleep(1); // Just wait.
    }
    return _waitKey;
}

bool Pop3Input::getInputModes()
{
    return _UseWindowsMessages;
}

void Pop3Input::setRawInput()
{
	_UseWindowsMessages = false;
}

void Pop3Input::setDirectInput()
{
	_UseWindowsMessages = true;
}

void Pop3Input::ToggleInputModes()
{
    _UseWindowsMessages = !_UseWindowsMessages;
}

bool Pop3Input::isFirstChar()
{
    return _firstChar;
}

const eastl::array<bool, MAX_KEYS>& Pop3Input::getState()
{
    return _keysDwn;
}

const Pop3MouseWheel& Pop3Input::getMouseWheel()
{
    return _mouseWheel;
}

void Pop3Input::resetMouseWheel()
{
    _mouseWheel = { 0.0f, 0.0f };
}

#if POP3_BUILD_USE_SDL2
#define _IsKeyDown(type) ((type == SDL_KEYDOWN || (type == SDL_MOUSEBUTTONDOWN)) ? true : false)
void Pop3Input::sortOutSpecialKeys(Pop3InputKey code, Uint32 type)
{
    static auto processKeyFlags = [](enum key_flags flag, const bool & down, UBYTE & f)
    {
        if (down)
        {
            f |= flag;
            return;
        }
        f &= ~flag;
    };
    switch (code)
    {
    case LB_KEY_RSHIFT:
    case LB_KEY_LSHIFT:
        processKeyFlags(key_flags::SHIFT, _IsKeyDown(type), _flags);
        break;
    case LB_KEY_RCONTROL:
    case LB_KEY_LCONTROL:
        processKeyFlags(key_flags::CONTROL, _IsKeyDown(type), _flags);
        break;
    case LB_KEY_LALT:
    case LB_KEY_RALT:
        processKeyFlags(key_flags::ALT, _IsKeyDown(type), _flags);
        break;
    default:;
    }
}
#else
Pop3InputKey Pop3Input::sortOutSpecialKeys(const Pop3WParam & wParam, const USHORT & KeyboardFlags, const USHORT & makeCode, const bool & down)
{
    int extended = ((KeyboardFlags & RI_KEY_E0) != 0);
    static const int SC_SHIFT_R = 54;
    static auto inputKey = Pop3InputKey::LB_KEY_NONE;
    static auto processKeyFlags = [](enum key_flags flag, const bool & down, UBYTE & f)
    {
        if (down)
        {
            f |= flag;
            return;
        }
        f &= ~flag;
    };
    inputKey = static_cast<Pop3InputKey>(wParam);

    switch (wParam)
    {
    case VK_SHIFT:
    {
        inputKey = (makeCode == SC_SHIFT_R) ? LB_KEY_RSHIFT : LB_KEY_LSHIFT;
        processKeyFlags(key_flags::SHIFT, down, _flags);
        break;
    }
    case VK_CONTROL:
    {
        inputKey = extended ? LB_KEY_RCONTROL : LB_KEY_LCONTROL;
        processKeyFlags(key_flags::CONTROL, down, _flags);
        break;
    }
    case VK_MENU:
    {
        inputKey = extended ? LB_KEY_RALT : LB_KEY_LALT;
        processKeyFlags(key_flags::ALT, down, _flags);
        break;
    }
    default:;
    }
    return inputKey;
}
#endif

void Pop3Input::handleTextInput(const char & c)
{
    if (_textMode)
    {
        //if (!_firstChar)
        {
            // Exit any waiting.
            if (_waiting)
            {
                _waitChar = c;
                _waiting = false;
            }

            _ptrs.Onmsg(c);
        }
        /*else*/ _firstChar = false;
    }
}

void Pop3Input::handleTextInput(wchar_t wide, char ansi)
{
    if (_textMode)
    {
        if (_waiting)
        {
            _waitChar = ansi;
            _waiting = false;
        }

        if (_ptrs.OnWideMsg)
            _ptrs.OnWideMsg(wide, ansi);
        else
            _ptrs.Onmsg(ansi);

        _firstChar = false;
    }
}

#if !POP3_BUILD_USE_SDL2
// The game window class is ANSI, so WM_CHAR carries bytes of the system code
// page: a DBCS character arrives as a lead and a trail byte (or as one 16-bit
// value). Convert to UTF-16 here so no consumer sees a sign-extended byte.
void Pop3Input::handleAnsiChar(Pop3WParam wParam)
{
    unsigned char& lead = s_ansiLead;
    unsigned char bytes[2] = {};
    int count = 0;

    if (wParam > 0xFF)
    {
        bytes[0] = static_cast<unsigned char>((wParam >> 8) & 0xFF);
        bytes[1] = static_cast<unsigned char>(wParam & 0xFF);
        count = 2;
        lead = 0;
    }
    else
    {
        const unsigned char b = static_cast<unsigned char>(wParam);
        if (lead)
        {
            bytes[0] = lead;
            bytes[1] = b;
            count = 2;
            lead = 0;
        }
        else if (b >= 0x80 && IsDBCSLeadByte(b))
        {
            lead = b;
            return;
        }
        else
        {
            bytes[0] = b;
            count = 1;
        }
    }

    wchar_t wide = 0;
    if (count == 1 && bytes[0] < 0x80)
        wide = bytes[0];
    else if (MultiByteToWideChar(CP_ACP, 0, reinterpret_cast<const char*>(bytes), count, &wide, 1) != 1 || wide == 0xFFFD)
        return;   // not convertible (a lone byte of a multi-byte sequence): drop it

    handleTextInput(wide, count == 1 ? static_cast<char>(bytes[0]) : static_cast<char>(0));
}

Pop3Result Pop3Input::ProcessEvent(Pop3WindowHandle hwnd, UINT msg, Pop3WParam wParam, Pop3LParam lParam)
{
    static const Pop3InputDispatchTable * dispatchPtr;
    static Pop3InputKey currKey;

    // RawInput
    static UINT dwSize;
    static LPBYTE lpb = nullptr;
    static RAWINPUT * raw;


    static auto KeyButtonPressed = [](const WPARAM & param, const USHORT & KeyboardFlags, const USHORT & makeCode, const bool & down)
    {
        currKey = sortOutSpecialKeys(param, KeyboardFlags, makeCode, down);
        
        if (_waitingKey)
        {
            _waitKey = currKey;
            _waitingKey = false;
        }

        if (currKey == LB_KEY_ESC)
            Pop3Input::resetKeys();

        _keysDwn[currKey] = down;
        if (_ptrs.PDT && _ptrs.PDT->OnKeyChange)
            _ptrs.PDT->OnKeyChange(currKey, _keysDwn[currKey], nullptr);
    };
    static auto MouseButtonPressed = [](const WPARAM & param, const USHORT & KeyboardFlags, const USHORT & makeCode, const bool & down, const Pop3Point & pos)
    {
        currKey = sortOutSpecialKeys(param, KeyboardFlags, makeCode, down);
        _keysDwn[currKey] = down;
        if (_ptrs.PDT && _ptrs.PDT->OnMouseChange)
            _ptrs.PDT->OnMouseChange(currKey, _keysDwn[currKey], pos.X, pos.Y, nullptr);
    };
    switch (msg)
    {
    case WM_MOUSEMOVE:
        if (_UseWindowsMessages)
        {
            // WM_MOUSEMOVE delivers window CLIENT pixels; the game cursor
            // lives in FRAMEBUFFER (game logical resolution) space. Map
            // through Pop3Screen::getPresentRect so a scaled window and the
            // maintas letterbox keep the cursor aligned - raw client pixels
            // are only correct at 1:1 window scale.
            {
                int clientX = GET_X_LPARAM(lParam);
                int clientY = GET_Y_LPARAM(lParam);
                int prX, prY, prW, prH;
                Pop3Screen::getPresentRect(prX, prY, prW, prH);
                if (prW > 0 && prH > 0 && *_ptrs.ScreenW > 0 && *_ptrs.ScreenH > 0)
                {
                    _mousePos.X = (int)(((long long)(clientX - prX) * (long long)*_ptrs.ScreenW) / prW);
                    _mousePos.Y = (int)(((long long)(clientY - prY) * (long long)*_ptrs.ScreenH) / prH);
                }
                else
                {
                    _mousePos.X = clientX;
                    _mousePos.Y = clientY;
                }
            }

            // Check mouse coords. Clamp to the LAST valid pixel (ScreenW-1 /
            // ScreenH-1); clamping to ScreenW/ScreenH parks the cursor one pixel
            // off-screen on the edge-scroll threshold -> "sticks at edge".
            if (_mousePos.X < 0)
                _mousePos.X = 0;
            else if (_mousePos.X > *_ptrs.ScreenW - 1)
                _mousePos.X = *_ptrs.ScreenW - 1;

            if (_mousePos.Y < 0)
                _mousePos.Y = 0;
            else if (_mousePos.Y > *_ptrs.ScreenH - 1)
                _mousePos.Y = *_ptrs.ScreenH - 1;
        }
        return 0;
    case WM_INPUT:
        if (!lpb)
        {
            GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, nullptr, &dwSize, sizeof(RAWINPUTHEADER));
            lpb = new BYTE[dwSize];
        }
        GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, lpb, &dwSize, sizeof(RAWINPUTHEADER));
        raw = reinterpret_cast<RAWINPUT*>(lpb);
        switch (raw->header.dwType)
        {
        case RIM_TYPEKEYBOARD: 
            switch (raw->data.keyboard.Message)
            {
            case WM_SYSKEYDOWN:
            case WM_KEYDOWN:
            case WM_SYSKEYUP:
            case WM_KEYUP:
                KeyButtonPressed(raw->data.keyboard.VKey, raw->data.keyboard.Flags, raw->data.keyboard.MakeCode,(raw->data.keyboard.Flags & RI_KEY_BREAK) == 0);
                return 0;
            default:; // Unsupported state.
            }
            break;
        case RIM_TYPEMOUSE:
            if (!_UseWindowsMessages)
            {
                if (raw->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)
                {
                    // Touch/pen/RDP: lLastX/Y are ABSOLUTE, normalized 0..65535
                    // over the primary screen (or the virtual desktop when
                    // MOUSE_VIRTUAL_DESKTOP is set) - never add them as deltas.
                    const bool virtualDesktop = (raw->data.mouse.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0;
                    const int screenLeft = virtualDesktop ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0;
                    const int screenTop = virtualDesktop ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0;
                    const int screenW = GetSystemMetrics(virtualDesktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN);
                    const int screenH = GetSystemMetrics(virtualDesktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);

                    POINT pt;
                    pt.x = screenLeft + (int)(((long long)raw->data.mouse.lLastX * screenW) / 65535);
                    pt.y = screenTop + (int)(((long long)raw->data.mouse.lLastY * screenH) / 65535);
                    ScreenToClient((HWND)hwnd, &pt);

                    // Client -> framebuffer through the present rect, same
                    // mapping as the WM_MOUSEMOVE path above.
                    int prX, prY, prW, prH;
                    Pop3Screen::getPresentRect(prX, prY, prW, prH);
                    if (prW > 0 && prH > 0 && *_ptrs.ScreenW > 0 && *_ptrs.ScreenH > 0)
                    {
                        _mousePos.X = (int)(((long long)(pt.x - prX) * (long long)*_ptrs.ScreenW) / prW);
                        _mousePos.Y = (int)(((long long)(pt.y - prY) * (long long)*_ptrs.ScreenH) / prH);
                    }
                    else
                    {
                        _mousePos.X = pt.x;
                        _mousePos.Y = pt.y;
                    }
                }
                else
                {
                    // Update Pointer Position (raw relative deltas accumulate here).
                    // The sub-pixel remainder is carried so slow movement below
                    // 100% is not rounded away.
                    int dx = raw->data.mouse.lLastX;
                    int dy = raw->data.mouse.lLastY;
                    if (_mouseSensitivityPct != 100)
                    {
                        _rawRemainderX += dx * _mouseSensitivityPct;
                        _rawRemainderY += dy * _mouseSensitivityPct;
                        dx = _rawRemainderX / 100;
                        dy = _rawRemainderY / 100;
                        _rawRemainderX -= dx * 100;
                        _rawRemainderY -= dy * 100;
                    }
                    _mousePos.X += dx;
                    _mousePos.Y += dy;
                }

                // Clamp to the LAST valid pixel (ScreenW-1/ScreenH-1):
                // clamping to ScreenW/ScreenH parks the cursor one pixel
                // off-screen on the edge-scroll threshold, so the map
                // edge-scrolls forever ("mouse sticks at edge").
                if (_mousePos.X < 0)
                    _mousePos.X = 0;
                else if (_mousePos.X > *_ptrs.ScreenW - 1)
                    _mousePos.X = *_ptrs.ScreenW - 1;

                if (_mousePos.Y < 0)
                    _mousePos.Y = 0;
                else if (_mousePos.Y > *_ptrs.ScreenH - 1)
                    _mousePos.Y = *_ptrs.ScreenH - 1;
            }

            // Check Mouse Buttons
            if ((raw->data.mouse.usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN) > 0)
            {
                MouseButtonPressed((*_ptrs.InvertMouseButtons) ? Pop3InputKey::LB_KEY_MOUSE1 : Pop3InputKey::LB_KEY_MOUSE0, raw->data.keyboard.Flags, raw->data.keyboard.MakeCode, true, _mousePos);
            }
            else if ((raw->data.mouse.usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP) > 0)
            {
                MouseButtonPressed((*_ptrs.InvertMouseButtons) ? Pop3InputKey::LB_KEY_MOUSE1 : Pop3InputKey::LB_KEY_MOUSE0, raw->data.keyboard.Flags, raw->data.keyboard.MakeCode, false, _mousePos);
            }

            if ((raw->data.mouse.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN) > 0)
            {
                MouseButtonPressed((*_ptrs.InvertMouseButtons) ? Pop3InputKey::LB_KEY_MOUSE0 : Pop3InputKey::LB_KEY_MOUSE1, raw->data.keyboard.Flags, raw->data.keyboard.MakeCode, true, _mousePos);
            }
            else if ((raw->data.mouse.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_UP) > 0)
            {
                MouseButtonPressed((*_ptrs.InvertMouseButtons) ? Pop3InputKey::LB_KEY_MOUSE0 : Pop3InputKey::LB_KEY_MOUSE1, raw->data.keyboard.Flags, raw->data.keyboard.MakeCode, false, _mousePos);
            }
             
            if ((raw->data.mouse.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN) > 0)
            {
                MouseButtonPressed(Pop3InputKey::LB_KEY_MOUSE2, raw->data.keyboard.Flags, raw->data.keyboard.MakeCode, true, _mousePos);
            }
            else if ((raw->data.mouse.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_UP) > 0)
            {
                MouseButtonPressed(Pop3InputKey::LB_KEY_MOUSE2, raw->data.keyboard.Flags, raw->data.keyboard.MakeCode, false, _mousePos);
            }
            
            if ((raw->data.mouse.usButtonFlags & RI_MOUSE_BUTTON_4_DOWN) > 0)
            {
                MouseButtonPressed(Pop3InputKey::LB_KEY_MOUSE3, raw->data.keyboard.Flags, raw->data.keyboard.MakeCode, true, _mousePos);
            }
            else if ((raw->data.mouse.usButtonFlags & RI_MOUSE_BUTTON_4_UP) > 0)
            {
                MouseButtonPressed(Pop3InputKey::LB_KEY_MOUSE3, raw->data.keyboard.Flags, raw->data.keyboard.MakeCode, false, _mousePos);
            }
            
            if ((raw->data.mouse.usButtonFlags & RI_MOUSE_BUTTON_5_DOWN) > 0)
            {
                MouseButtonPressed(Pop3InputKey::LB_KEY_MOUSE4, raw->data.keyboard.Flags, raw->data.keyboard.MakeCode, true, _mousePos);
            }
            else if ((raw->data.mouse.usButtonFlags & RI_MOUSE_BUTTON_5_UP) > 0)
            {
                MouseButtonPressed(Pop3InputKey::LB_KEY_MOUSE4, raw->data.keyboard.Flags, raw->data.keyboard.MakeCode, false, _mousePos);
            }
            else if ((raw->data.mouse.usButtonFlags & RI_MOUSE_WHEEL) > 0)
            {
                _mouseWheel.V += static_cast<float>(static_cast<signed short>(raw->data.mouse.usButtonData)) / static_cast<float>(WHEEL_DELTA);
            }
            else if ((raw->data.mouse.usButtonFlags & RI_MOUSE_HWHEEL) > 0)
            {
                _mouseWheel.H += static_cast<float>(static_cast<signed short>(raw->data.mouse.usButtonData)) / static_cast<float>(WHEEL_DELTA);
            }
        default:;// Unsupported  device.
        }
        return 0;
    case WM_CHAR:
        Pop3Input::handleAnsiChar(wParam);
        return 0;
    default:;
    }
    return DefWindowProc((HWND)hwnd, msg, (WPARAM)wParam, (LPARAM)lParam);
}
#else
void Pop3Input::ProcessEvent(const SDL_Event & ev)
{
    static auto inputKey = Pop3InputKey::LB_KEY_NONE;
    static const Pop3InputDispatchTable * dispatchPtr;
    static SDL_Scancode code;

    code = ev.key.keysym.scancode;

    switch (ev.type)
    {
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        code = static_cast<SDL_Scancode>(ev.button.button + MOUSE_ENUM_OFFSET);
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        inputKey = static_cast<Pop3InputKey>(code);
        dispatchPtr = GetCurrentDisPatchPtr();
        sortOutSpecialKeys(inputKey, ev.type);
        _keysDwn[inputKey] = _IsKeyDown(ev.type);
        break;
    default:;
    }

    switch (ev.type)
    {
    case SDL_MOUSEMOTION:
        // Update Pointer Position
        _mousePos.X = ev.button.x;
        _mousePos.Y = ev.button.y;
        break;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        dispatchPtr->OnKeyChange(inputKey, _keysDwn[inputKey], nullptr);
        break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        dispatchPtr->OnMouseChange(inputKey, _keysDwn[inputKey], ev.button.x, ev.button.y, nullptr);
        break;
    case SDL_TEXTINPUT:
        handleTextInput(ev.text.text[0]);
        break;
    default: ASSERT(false);
    }
}
#endif

void Pop3Input::EnterTextMode()
{
#if POP3_BUILD_USE_SDL2
    SDL_StartTextInput();
#endif
    _textMode = true;
    _firstChar = true;
}

void Pop3Input::ExitTextMode()
{
#if POP3_BUILD_USE_SDL2
    SDL_StopTextInput();
#endif
    _textMode = false;
}
