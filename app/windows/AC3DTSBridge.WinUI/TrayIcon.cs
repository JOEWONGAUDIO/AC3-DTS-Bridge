using System.ComponentModel;
using System.Runtime.InteropServices;
namespace Ac3DtsBridge;

// Shell notification icon owned by the WinUI window; no second UI framework.
// https://learn.microsoft.com/windows/win32/api/shellapi/nf-shellapi-shell_notifyiconw
internal sealed class TrayIcon : IDisposable
{
    private const uint CallbackMessage = 0x8000 + 86;
    private readonly IntPtr window;
    private readonly SubclassProc callback;
    private readonly Action show, exit;
    private readonly uint taskbarCreated;
    private NotifyData data;
    private bool disposed;
    public TrayIcon(IntPtr window, string iconPath, Action show, Action exit)
    {
        this.window = window; this.show = show; this.exit = exit;
        callback = WindowMessage;
        taskbarCreated = RegisterWindowMessage("TaskbarCreated");
        data = new NotifyData
        {
            Size = (uint)Marshal.SizeOf<NotifyData>(), Window = window, Id = 1,
            Flags = 1 | 2 | 4 | 0x80, Message = CallbackMessage,
            Icon = LoadImage(IntPtr.Zero, iconPath, 1, 0, 0, 0x10 | 0x40),
            Tip = "AC3-DTS Bridge", Info = "", InfoTitle = ""
        };
        if (data.Icon == IntPtr.Zero) throw new Win32Exception(Marshal.GetLastWin32Error(), "无法加载托盘图标");
        if (!SetWindowSubclass(window, callback, 0xAC3, 0))
        {
            DestroyIcon(data.Icon); throw new Win32Exception("无法创建托盘消息回调");
        }
        if (!AddIcon())
        {
            RemoveWindowSubclass(window, callback, 0xAC3); DestroyIcon(data.Icon);
            throw new Win32Exception("无法添加系统托盘图标");
        }
    }
    private bool AddIcon()
    {
        if (!ShellNotifyIcon(0, ref data)) return false;
        data.Version = 4; ShellNotifyIcon(4, ref data); return true;
    }
    private IntPtr WindowMessage(IntPtr hwnd, uint message, nuint wParam, nint lParam, nuint id, nuint reference)
    {
        try
        {
            if (!disposed && taskbarCreated != 0 && message == taskbarCreated) AddIcon();
            if (!disposed && message == CallbackMessage)
            {
                uint action = (uint)((long)lParam & 0xffff);
                if (action is 0x400 or 0x401 or 0x203) show();
                else if (action is 0x7b or 0x205) ShowMenu(wParam);
                return IntPtr.Zero;
            }
        }
        catch (Exception e) { Diagnostics.Log("Tray: " + e); }
        return DefSubclassProc(hwnd, message, wParam, lParam);
    }
    private void ShowMenu(nuint position)
    {
        IntPtr menu = CreatePopupMenu(); if (menu == IntPtr.Zero) return;
        try
        {
            AppendMenu(menu, 0, 1, "打开 AC3-DTS Bridge");
            AppendMenu(menu, 0x800, 0, null);
            AppendMenu(menu, 0, 2, "退出");
            int x = (short)((ulong)position & 0xffff), y = (short)(((ulong)position >> 16) & 0xffff);
            if (x == -1 && y == -1) { GetCursorPos(out var point); x = point.X; y = point.Y; }
            SetForegroundWindow(window);
            uint selected = TrackPopupMenuEx(menu, 0x100 | 0x2, x, y, window, IntPtr.Zero);
            PostMessage(window, 0, 0, 0);
            ShellNotifyIcon(3, ref data);
            if (selected == 1) show(); else if (selected == 2) exit();
        }
        finally { DestroyMenu(menu); }
    }
    public void Dispose()
    {
        if (disposed) return; disposed = true;
        ShellNotifyIcon(2, ref data); RemoveWindowSubclass(window, callback, 0xAC3); DestroyIcon(data.Icon);
        GC.KeepAlive(callback);
    }
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct NotifyData
    {
        public uint Size; public IntPtr Window; public uint Id, Flags, Message; public IntPtr Icon;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)] public string Tip;
        public uint State, StateMask;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)] public string Info;
        public uint Version;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)] public string InfoTitle;
        public uint InfoFlags; public Guid Guid; public IntPtr BalloonIcon;
    }
    [StructLayout(LayoutKind.Sequential)] private struct Point { public int X, Y; }
    [UnmanagedFunctionPointer(CallingConvention.Winapi)]
    private delegate IntPtr SubclassProc(IntPtr hwnd, uint message, nuint wParam, nint lParam, nuint id, nuint reference);
    [DllImport("shell32.dll", EntryPoint = "Shell_NotifyIconW", CharSet = CharSet.Unicode)] [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool ShellNotifyIcon(uint message, ref NotifyData data);
    [DllImport("comctl32.dll")] [return: MarshalAs(UnmanagedType.Bool)] private static extern bool SetWindowSubclass(IntPtr hwnd, SubclassProc callback, nuint id, nuint reference);
    [DllImport("comctl32.dll")] [return: MarshalAs(UnmanagedType.Bool)] private static extern bool RemoveWindowSubclass(IntPtr hwnd, SubclassProc callback, nuint id);
    [DllImport("comctl32.dll")] private static extern IntPtr DefSubclassProc(IntPtr hwnd, uint message, nuint wParam, nint lParam);
    [DllImport("user32.dll", EntryPoint = "RegisterWindowMessageW", CharSet = CharSet.Unicode)] private static extern uint RegisterWindowMessage(string name);
    [DllImport("user32.dll", EntryPoint = "LoadImageW", CharSet = CharSet.Unicode, SetLastError = true)] private static extern IntPtr LoadImage(IntPtr instance, string path, uint type, int width, int height, uint flags);
    [DllImport("user32.dll")] [return: MarshalAs(UnmanagedType.Bool)] private static extern bool DestroyIcon(IntPtr icon);
    [DllImport("user32.dll")] private static extern IntPtr CreatePopupMenu();
    [DllImport("user32.dll", EntryPoint = "AppendMenuW", CharSet = CharSet.Unicode)] [return: MarshalAs(UnmanagedType.Bool)] private static extern bool AppendMenu(IntPtr menu, uint flags, nuint id, string? text);
    [DllImport("user32.dll")] private static extern uint TrackPopupMenuEx(IntPtr menu, uint flags, int x, int y, IntPtr hwnd, IntPtr parameters);
    [DllImport("user32.dll")] [return: MarshalAs(UnmanagedType.Bool)] private static extern bool DestroyMenu(IntPtr menu);
    [DllImport("user32.dll")] [return: MarshalAs(UnmanagedType.Bool)] private static extern bool GetCursorPos(out Point point);
    [DllImport("user32.dll")] [return: MarshalAs(UnmanagedType.Bool)] private static extern bool SetForegroundWindow(IntPtr hwnd);
    [DllImport("user32.dll", EntryPoint = "PostMessageW")] [return: MarshalAs(UnmanagedType.Bool)] private static extern bool PostMessage(IntPtr hwnd, uint message, nuint wParam, nint lParam);
}
