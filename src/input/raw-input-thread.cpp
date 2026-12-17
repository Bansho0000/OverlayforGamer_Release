/*
Overlay for Gamer
Copyright (C) 2026 Overlay for Gamer Contributors

SPDX-License-Identifier: GPL-2.0-or-later

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include "input/raw-input-thread.hpp"

#include "logic/japanese-key-logic.hpp"

#include <util/base.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace ofg {

#ifdef _WIN32

namespace {

constexpr wchar_t kWindowClassName[] = L"OFG_RawInputMessageWindow";
constexpr USHORT kUsagePageGenericDesktop = 0x01;
constexpr USHORT kUsageMouse = 0x02;
constexpr USHORT kUsageKeyboard = 0x06;
constexpr USHORT kMakeCodeRightShift = 0x36;

HINSTANCE get_current_module_handle()
{
	HMODULE module = nullptr;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
				   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			   reinterpret_cast<LPCWSTR>(&get_current_module_handle),
			   &module);
	return module;
}

const char *map_keyboard_name(const RAWKEYBOARD &kb)
{
	// Ignore fake shift / overrun / prefix packets.
	if (kb.VKey == 255) {
		return nullptr;
	}

	const bool is_e0 = (kb.Flags & RI_KEY_E0) != 0;
	const bool is_e1 = (kb.Flags & RI_KEY_E1) != 0;

	if (is_e1 && kb.VKey == VK_PAUSE) {
		return "key.Pause";
	}

	// Letters A-Z
	if (kb.VKey >= 'A' && kb.VKey <= 'Z') {
		static constexpr const char *kLetters[26] = {
			"key.A", "key.B", "key.C", "key.D", "key.E", "key.F",
			"key.G", "key.H", "key.I", "key.J", "key.K", "key.L",
			"key.M", "key.N", "key.O", "key.P", "key.Q", "key.R",
			"key.S", "key.T", "key.U", "key.V", "key.W", "key.X",
			"key.Y", "key.Z",
		};
		return kLetters[kb.VKey - 'A'];
	}

	// Top-row digits 0-9
	if (kb.VKey >= '0' && kb.VKey <= '9') {
		static constexpr const char *kDigits[10] = {
			"key.0", "key.1", "key.2", "key.3", "key.4",
			"key.5", "key.6", "key.7", "key.8", "key.9",
		};
		return kDigits[kb.VKey - '0'];
	}

	// Function keys F1-F24
	if (kb.VKey >= VK_F1 && kb.VKey <= VK_F24) {
		static constexpr const char *kFunctionKeys[24] = {
			"key.F1",  "key.F2",  "key.F3",  "key.F4",  "key.F5",
			"key.F6",  "key.F7",  "key.F8",  "key.F9",  "key.F10",
			"key.F11", "key.F12", "key.F13", "key.F14", "key.F15",
			"key.F16", "key.F17", "key.F18", "key.F19", "key.F20",
			"key.F21", "key.F22", "key.F23", "key.F24",
		};
		return kFunctionKeys[kb.VKey - VK_F1];
	}

	// Numpad digits 0-9 (when NumLock is on)
	if (kb.VKey >= VK_NUMPAD0 && kb.VKey <= VK_NUMPAD9) {
		static constexpr const char *kNumpadDigits[10] = {
			"key.Numpad0", "key.Numpad1", "key.Numpad2",
			"key.Numpad3", "key.Numpad4", "key.Numpad5",
			"key.Numpad6", "key.Numpad7", "key.Numpad8",
			"key.Numpad9",
		};
		return kNumpadDigits[kb.VKey - VK_NUMPAD0];
	}

	switch (kb.VKey) {
	// Left / Right modifiers distinguished by MakeCode and E0 flag
	case VK_SHIFT:
		// Shift packets with the E0 flag are "fake shifts" that Windows
		// sends around NumLock + navigation keys; they are not real
		// Shift key presses.
		if (is_e0) {
			return nullptr;
		}
		return (kb.MakeCode == kMakeCodeRightShift) ? "key.RShift"
							    : "key.LShift";
	case VK_LSHIFT:
		return "key.LShift";
	case VK_RSHIFT:
		return "key.RShift";
	case VK_CONTROL:
		return is_e0 ? "key.RCtrl" : "key.LCtrl";
	case VK_LCONTROL:
		return "key.LCtrl";
	case VK_RCONTROL:
		return "key.RCtrl";
	case VK_MENU:
		return is_e0 ? "key.RAlt" : "key.LAlt";
	case VK_LMENU:
		return "key.LAlt";
	case VK_RMENU:
		return "key.RAlt";

	// Core keys
	case VK_ESCAPE:
		return "key.Esc";
	case VK_TAB:
		return "key.Tab";
	case VK_CAPITAL:
		return "key.CapsLock";
	case VK_SPACE:
		return "key.Space";
	case VK_RETURN:
		return is_e0 ? "key.NumpadEnter" : "key.Enter";
	case VK_BACK:
		return "key.Backspace";

	// Arrow & navigation keys (E0 distinguishes dedicated keys from numpad)
	case VK_UP:
		return is_e0 ? "key.Up" : "key.Numpad8";
	case VK_DOWN:
		return is_e0 ? "key.Down" : "key.Numpad2";
	case VK_LEFT:
		return is_e0 ? "key.Left" : "key.Numpad4";
	case VK_RIGHT:
		return is_e0 ? "key.Right" : "key.Numpad6";
	case VK_INSERT:
		return is_e0 ? "key.Insert" : "key.Numpad0";
	case VK_DELETE:
		return is_e0 ? "key.Delete" : "key.NumpadDecimal";
	case VK_HOME:
		return is_e0 ? "key.Home" : "key.Numpad7";
	case VK_END:
		return is_e0 ? "key.End" : "key.Numpad1";
	case VK_PRIOR:
		return is_e0 ? "key.PageUp" : "key.Numpad9";
	case VK_NEXT:
		return is_e0 ? "key.PageDown" : "key.Numpad3";
	case VK_CLEAR:
		return "key.Numpad5";

	// System / Lock / Windows keys
	case VK_LWIN:
		return "key.LWin";
	case VK_RWIN:
		return "key.RWin";
	case VK_APPS:
		return "key.Apps";
	case VK_SNAPSHOT:
		return "key.PrintScreen";
	case VK_SCROLL:
		return "key.ScrollLock";
	case VK_PAUSE:
		return "key.Pause";
	case VK_NUMLOCK:
		return "key.NumLock";

	// Numpad operators
	case VK_MULTIPLY:
		return "key.NumpadMultiply";
	case VK_ADD:
		return "key.NumpadAdd";
	case VK_SUBTRACT:
		return "key.NumpadSubtract";
	case VK_DECIMAL:
		return "key.NumpadDecimal";
	case VK_DIVIDE:
		return "key.NumpadDivide";

	// OEM / Symbol keys
	case VK_OEM_1:
		return "key.Semicolon";
	case VK_OEM_PLUS:
		return "key.Equal";
	case VK_OEM_COMMA:
		return "key.Comma";
	case VK_OEM_MINUS:
		return "key.Minus";
	case VK_OEM_PERIOD:
		return "key.Period";
	case VK_OEM_2:
		return "key.Slash";
	case VK_OEM_3:
		return "key.Grave";
	case VK_OEM_4:
		return "key.LBracket";
	case VK_OEM_5:
		return "key.Backslash";
	case VK_OEM_6:
		return "key.RBracket";
	case VK_OEM_7:
		return "key.Quote";
	case VK_OEM_102:
		return "key.Oem102";

	// Japanese keyboard / IME keys
	case VK_CONVERT:
		return "key.Convert";
	case VK_NONCONVERT:
		return "key.NonConvert";
	case VK_KANA:
		return "key.Kana";

	default:
		// JIS keyboards send IME virtual keys (0xF0-0xFD) for the Eisu and
		// Katakana Hiragana keys instead of VK_CAPITAL / VK_KANA.
		return map_japanese_ime_key(kb.VKey, kb.MakeCode, is_e0);
	}
}

void unregister_raw_input_devices()
{
	RAWINPUTDEVICE devices[2] = {};
	devices[0].usUsagePage = kUsagePageGenericDesktop;
	devices[0].usUsage = kUsageKeyboard;
	devices[0].dwFlags = RIDEV_REMOVE;
	devices[0].hwndTarget = nullptr;

	devices[1].usUsagePage = kUsagePageGenericDesktop;
	devices[1].usUsage = kUsageMouse;
	devices[1].dwFlags = RIDEV_REMOVE;
	devices[1].hwndTarget = nullptr;

	RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE));
}

struct WindowContext {
	RawInputCallbacks *callbacks = nullptr;
	std::vector<uint8_t> *raw_buffer = nullptr;
};

void dispatch_keyboard(const RAWKEYBOARD &kb, const RawInputCallbacks &callbacks)
{
	if (!callbacks.on_button) {
		return;
	}
	const char *name = map_keyboard_name(kb);
	if (!name) {
		return;
	}
	const bool pressed = (kb.Flags & RI_KEY_BREAK) == 0;
	callbacks.on_button(name, pressed);
}

void dispatch_mouse(const RAWMOUSE &mouse, const RawInputCallbacks &callbacks)
{
	if ((mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0 &&
	    (mouse.lLastX != 0 || mouse.lLastY != 0) &&
	    callbacks.on_mouse_move) {
		callbacks.on_mouse_move(static_cast<int32_t>(mouse.lLastX),
					static_cast<int32_t>(mouse.lLastY));
	}

	const USHORT flags = mouse.usButtonFlags;
	if (flags == 0) {
		return;
	}

	if (callbacks.on_button) {
		if (flags & RI_MOUSE_LEFT_BUTTON_DOWN) {
			callbacks.on_button("mouse.left", true);
		}
		if (flags & RI_MOUSE_LEFT_BUTTON_UP) {
			callbacks.on_button("mouse.left", false);
		}
		if (flags & RI_MOUSE_RIGHT_BUTTON_DOWN) {
			callbacks.on_button("mouse.right", true);
		}
		if (flags & RI_MOUSE_RIGHT_BUTTON_UP) {
			callbacks.on_button("mouse.right", false);
		}
		if (flags & RI_MOUSE_MIDDLE_BUTTON_DOWN) {
			callbacks.on_button("mouse.middle", true);
		}
		if (flags & RI_MOUSE_MIDDLE_BUTTON_UP) {
			callbacks.on_button("mouse.middle", false);
		}
		if (flags & RI_MOUSE_BUTTON_4_DOWN) {
			callbacks.on_button("mouse.x1", true);
		}
		if (flags & RI_MOUSE_BUTTON_4_UP) {
			callbacks.on_button("mouse.x1", false);
		}
		if (flags & RI_MOUSE_BUTTON_5_DOWN) {
			callbacks.on_button("mouse.x2", true);
		}
		if (flags & RI_MOUSE_BUTTON_5_UP) {
			callbacks.on_button("mouse.x2", false);
		}
	}

	if ((flags & RI_MOUSE_WHEEL) && callbacks.on_wheel) {
		const SHORT delta = static_cast<SHORT>(mouse.usButtonData);
		if (delta > 0) {
			callbacks.on_wheel(true);
		} else if (delta < 0) {
			callbacks.on_wheel(false);
		}
	}
}

void handle_wm_input(HRAWINPUT hraw, WindowContext *ctx)
{
	if (!ctx || !ctx->callbacks || !ctx->raw_buffer) {
		return;
	}

	UINT size = 0;
	if (GetRawInputData(hraw, RID_INPUT, nullptr, &size,
			    sizeof(RAWINPUTHEADER)) != 0 ||
	    size == 0) {
		return;
	}

	if (ctx->raw_buffer->size() < size) {
		ctx->raw_buffer->resize(size);
	}

	const UINT bytes_read =
		GetRawInputData(hraw, RID_INPUT, ctx->raw_buffer->data(), &size,
				sizeof(RAWINPUTHEADER));
	if (bytes_read == static_cast<UINT>(-1) ||
	    bytes_read < sizeof(RAWINPUTHEADER)) {
		return;
	}

	const auto *raw =
		reinterpret_cast<const RAWINPUT *>(ctx->raw_buffer->data());
	if (raw->header.dwType == RIM_TYPEKEYBOARD) {
		dispatch_keyboard(raw->data.keyboard, *ctx->callbacks);
	} else if (raw->header.dwType == RIM_TYPEMOUSE) {
		dispatch_mouse(raw->data.mouse, *ctx->callbacks);
	}
}

LRESULT CALLBACK raw_input_wnd_proc(HWND hwnd, UINT msg, WPARAM wparam,
				    LPARAM lparam)
{
	if (msg == WM_NCCREATE) {
		const auto *cs = reinterpret_cast<const CREATESTRUCTW *>(lparam);
		SetWindowLongPtrW(
			hwnd, GWLP_USERDATA,
			reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
		return TRUE;
	}

	auto *ctx = reinterpret_cast<WindowContext *>(
		GetWindowLongPtrW(hwnd, GWLP_USERDATA));

	switch (msg) {
	case WM_INPUT:
		handle_wm_input(reinterpret_cast<HRAWINPUT>(lparam), ctx);
		// Microsoft requires DefWindowProc for WM_INPUT (RIM_INPUT) so
		// the system can clean up; it is harmless for RIM_INPUTSINK.
		return DefWindowProcW(hwnd, msg, wparam, lparam);
	case WM_CLOSE:
		unregister_raw_input_devices();
		DestroyWindow(hwnd);
		return 0;
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	default:
		return DefWindowProcW(hwnd, msg, wparam, lparam);
	}
}

} // namespace

#endif // _WIN32

RawInputThread::~RawInputThread()
{
	stop();
}

bool RawInputThread::start(RawInputCallbacks callbacks)
{
#ifdef _WIN32
	if (thread_.joinable()) {
		return true;
	}

	callbacks_ = std::move(callbacks);
	{
		std::lock_guard<std::mutex> lock(start_mutex_);
		start_finished_ = false;
		start_succeeded_ = false;
	}

	thread_ = std::thread(&RawInputThread::thread_main, this);

	{
		std::unique_lock<std::mutex> lock(start_mutex_);
		start_cv_.wait(lock, [this]() { return start_finished_; });
	}

	if (!start_succeeded_) {
		if (thread_.joinable()) {
			thread_.join();
		}
		hwnd_ = nullptr;
		thread_id_ = 0;
		return false;
	}
	return true;
#else
	(void)callbacks;
	return false;
#endif
}

void RawInputThread::stop()
{
#ifdef _WIN32
	if (!thread_.joinable()) {
		return;
	}

	if (hwnd_ != nullptr) {
		PostMessageW(static_cast<HWND>(hwnd_), WM_CLOSE, 0, 0);
	} else if (thread_id_ != 0) {
		PostThreadMessageW(thread_id_, WM_QUIT, 0, 0);
	}

	thread_.join();
	hwnd_ = nullptr;
	thread_id_ = 0;
#endif
}

bool RawInputThread::is_running() const
{
	return thread_.joinable();
}

void RawInputThread::thread_main()
{
#ifdef _WIN32
	const HINSTANCE hinstance = get_current_module_handle();

	WNDCLASSEXW wc = {};
	wc.cbSize = sizeof(WNDCLASSEXW);
	wc.lpfnWndProc = raw_input_wnd_proc;
	wc.hInstance = hinstance;
	wc.lpszClassName = kWindowClassName;

	const ATOM class_atom = RegisterClassExW(&wc);
	if (class_atom == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
		blog(LOG_ERROR,
		     "[overlay-for-gamer] RegisterClassExW failed (error=%lu)",
		     GetLastError());
		std::lock_guard<std::mutex> lock(start_mutex_);
		start_succeeded_ = false;
		start_finished_ = true;
		start_cv_.notify_one();
		return;
	}

	raw_buffer_.reserve(128);
	WindowContext ctx{&callbacks_, &raw_buffer_};

	HWND hwnd = CreateWindowExW(0, kWindowClassName, L"", 0, 0, 0, 0, 0,
				    HWND_MESSAGE, nullptr, hinstance, &ctx);
	if (!hwnd) {
		blog(LOG_ERROR,
		     "[overlay-for-gamer] CreateWindowExW(HWND_MESSAGE) failed (error=%lu)",
		     GetLastError());
		if (class_atom != 0) {
			UnregisterClassW(kWindowClassName, hinstance);
		}
		std::lock_guard<std::mutex> lock(start_mutex_);
		start_succeeded_ = false;
		start_finished_ = true;
		start_cv_.notify_one();
		return;
	}

	RAWINPUTDEVICE devices[2] = {};
	devices[0].usUsagePage = kUsagePageGenericDesktop;
	devices[0].usUsage = kUsageKeyboard;
	devices[0].dwFlags = RIDEV_INPUTSINK;
	devices[0].hwndTarget = hwnd;

	devices[1].usUsagePage = kUsagePageGenericDesktop;
	devices[1].usUsage = kUsageMouse;
	devices[1].dwFlags = RIDEV_INPUTSINK;
	devices[1].hwndTarget = hwnd;

	if (!RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE))) {
		blog(LOG_ERROR,
		     "[overlay-for-gamer] RegisterRawInputDevices failed (error=%lu)",
		     GetLastError());
		DestroyWindow(hwnd);
		if (class_atom != 0) {
			UnregisterClassW(kWindowClassName, hinstance);
		}
		std::lock_guard<std::mutex> lock(start_mutex_);
		start_succeeded_ = false;
		start_finished_ = true;
		start_cv_.notify_one();
		return;
	}

	{
		std::lock_guard<std::mutex> lock(start_mutex_);
		hwnd_ = hwnd;
		thread_id_ = GetCurrentThreadId();
		start_succeeded_ = true;
		start_finished_ = true;
		start_cv_.notify_one();
	}

	blog(LOG_INFO, "[overlay-for-gamer] Raw Input thread started");

	MSG msg = {};
	while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}

	if (class_atom != 0) {
		UnregisterClassW(kWindowClassName, hinstance);
	}

	blog(LOG_INFO, "[overlay-for-gamer] Raw Input thread stopped");
#endif
}

} // namespace ofg
