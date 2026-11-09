using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Text;

namespace Wayfarer.Core;

[SupportedOSPlatform("windows")]
public static class CredentialStore
{
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct Credential
    {
        public uint Flags, Type;
        public string TargetName;
        public string? Comment;
        public System.Runtime.InteropServices.ComTypes.FILETIME LastWritten;
        public uint CredentialBlobSize;
        public IntPtr CredentialBlob;
        public uint Persist, AttributeCount;
        public IntPtr Attributes;
        public string? TargetAlias;
        public string UserName;
    }
    [DllImport("advapi32.dll", EntryPoint = "CredReadW", CharSet = CharSet.Unicode, SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)] private static extern bool Read(string target, uint type, uint flags, out IntPtr credential);
    [DllImport("advapi32.dll", EntryPoint = "CredWriteW", CharSet = CharSet.Unicode, SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)] private static extern bool Write(ref Credential credential, uint flags);
    [DllImport("advapi32.dll", EntryPoint = "CredDeleteW", CharSet = CharSet.Unicode, SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)] private static extern bool Delete(string target, uint type, uint flags);
    [DllImport("advapi32.dll")] private static extern void CredFree(IntPtr credential);
    private static string User(CharacterProfile c) => c.ServerId + ":" + c.Id;
    private static string Target(CharacterProfile c) => "MajorMUD-Wayfarer/" + User(c);
    private static string? ReadTarget(string target, string user)
    {
        if (!Read(target, 1, 0, out IntPtr pointer))
        {
            int error = Marshal.GetLastWin32Error(); if (error == 1168) return null;
            throw new Win32Exception(error);
        }
        try
        {
            var cred = Marshal.PtrToStructure<Credential>(pointer);
            return cred.UserName == user ? Marshal.PtrToStringUni(cred.CredentialBlob, checked((int)cred.CredentialBlobSize / 2)) : null;
        }
        finally { CredFree(pointer); }
    }
    public static string? Get(CharacterProfile c) => ReadTarget(Target(c), User(c)) ??
        ReadTarget(User(c) + "@MajorMUD-Wayfarer", User(c)) ?? ReadTarget("MajorMUD-Wayfarer", User(c));
    public static void Set(CharacterProfile c, string password)
    {
        if (password.Length == 0) { Forget(c); return; }
        byte[] bytes = Encoding.Unicode.GetBytes(password); IntPtr pointer = Marshal.AllocHGlobal(bytes.Length);
        try
        {
            Marshal.Copy(bytes, 0, pointer, bytes.Length);
            var credential = new Credential { Type = 1, TargetName = Target(c), UserName = User(c), CredentialBlob = pointer, CredentialBlobSize = (uint)bytes.Length, Persist = 2 };
            if (!Write(ref credential, 0)) throw new Win32Exception(Marshal.GetLastWin32Error());
        }
        finally
        {
            Array.Clear(bytes); Marshal.Copy(bytes, 0, pointer, bytes.Length); Marshal.FreeHGlobal(pointer);
        }
    }
    public static void Forget(CharacterProfile c)
    {
        foreach (string target in new[] { Target(c), User(c) + "@MajorMUD-Wayfarer", "MajorMUD-Wayfarer" })
        {
            if (ReadTarget(target, User(c)) is null) continue;
            if (!Delete(target, 1, 0) && Marshal.GetLastWin32Error() != 1168) throw new Win32Exception(Marshal.GetLastWin32Error());
        }
    }
}
