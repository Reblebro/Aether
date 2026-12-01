using System.Runtime.InteropServices;
using System.Text;
using System.IO;
using System.Reflection;

internal static class Policy
{
    // Load only the shipped native policy from the absolute installation path.
    static Policy(){
        NativeLibrary.SetDllImportResolver(typeof(Policy).Assembly,(name,assembly,path)=>
            name=="assets\\aether-policy.dll"?NativeLibrary.Load(Path.Combine(AppContext.BaseDirectory,"assets","aether-policy.dll")):IntPtr.Zero);
    }
    [DllImport("assets\\aether-policy.dll", CallingConvention=CallingConvention.Cdecl)]
    private static extern int resolve_input([MarshalAs(UnmanagedType.LPUTF8Str)] string input, byte[] output, UIntPtr size, out int alias);
    [DllImport("assets\\aether-policy.dll", CallingConvention=CallingConvention.Cdecl)]
    private static extern int navigation_allowed([MarshalAs(UnmanagedType.LPUTF8Str)] string uri);
    [DllImport("assets\\aether-policy.dll", CallingConvention=CallingConvention.Cdecl)]
    private static extern int secure_web_url([MarshalAs(UnmanagedType.LPUTF8Str)] string uri);
    internal static bool Allowed(string? uri) => uri is not null && !uri.Contains('\0') && navigation_allowed(uri)!=0;
    internal static bool Persistable(string? uri) => uri is not null && !uri.Contains('\0') && secure_web_url(uri)!=0;
    internal static string? Resolve(string input)
    {
        var bytes=new byte[8192];
        if(input.Contains('\0') || resolve_input(input,bytes,(UIntPtr)bytes.Length,out _)==0) return null;
        var value=Encoding.UTF8.GetString(bytes,0,Array.IndexOf(bytes,(byte)0));
        return Persistable(value)?value:null;
    }
}
