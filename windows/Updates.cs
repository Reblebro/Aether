using System.IO;
using System.Net.Http;
using System.Text.Json;
using System.Text.RegularExpressions;
internal static class Updates
{
    // Metadata discovery only; never stage/execute unsigned installers.
    internal const int MaxMetadata=2*1024*1024;
    internal const long MaxInstaller=256L*1024*1024;
    internal static async Task<byte[]> ReadBounded(Stream stream,int limit,CancellationToken cancellation)
    {
        using var mem=new MemoryStream();
        var buffer=new byte[8192];int n;
        while((n=await stream.ReadAsync(buffer.AsMemory(),cancellation))>0){
            if(mem.Length+n>limit)throw new InvalidDataException("Update metadata too large");
            mem.Write(buffer,0,n);
        }
        return mem.ToArray();
    }
    internal static string Inspect(byte[] data,string installed)
    {
        using var doc=JsonDocument.Parse(data);var r=doc.RootElement;
        if(r.GetProperty("draft").GetBoolean()||r.GetProperty("prerelease").GetBoolean())return "No compatible stable update";
        string tag=r.GetProperty("tag_name").GetString()??"";
        if(!Regex.IsMatch(tag,@"\Av(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\z")||!Version.TryParse(tag[1..],out var v))return "Update rejected";
        if(v<=Version.Parse(installed))return "Current stable version";
        string asset="Aether-"+tag+"-Windows-x86_64.exe";
        var matches=r.GetProperty("assets").EnumerateArray().Where(a=>a.GetProperty("name").GetString()==asset).ToArray();
        if(matches.Length==0)return "No compatible Windows update";
        if(matches.Length!=1)return "Update rejected";
        var a=matches[0];var expected="https://github.com/Reblebro/Aether/releases/download/"+tag+"/"+asset;
        if(a.GetProperty("browser_download_url").GetString()!=expected||a.GetProperty("state").GetString()!="uploaded"||!a.TryGetProperty("digest",out var digest)||digest.ValueKind!=JsonValueKind.String||!Regex.IsMatch(digest.GetString()??"",@"\Asha256:[a-f0-9]{64}\z")||!a.TryGetProperty("size",out var size)||!size.TryGetInt64(out var length)||length<1||length>MaxInstaller)return "Update rejected";
        return "Windows update "+tag+" available; signed installer required";
    }
    internal static async Task<string> Check(string installed,CancellationToken cancellation=default)
    {
        if(!OperatingSystem.IsWindows()||System.Runtime.InteropServices.RuntimeInformation.ProcessArchitecture!=System.Runtime.InteropServices.Architecture.X64)return "Unsupported update platform";
        using var deadline=CancellationTokenSource.CreateLinkedTokenSource(cancellation);
        deadline.CancelAfter(TimeSpan.FromSeconds(8));var token=deadline.Token;
        using var handler=new HttpClientHandler{AllowAutoRedirect=false};
        using var http=new HttpClient(handler){Timeout=Timeout.InfiniteTimeSpan};
        http.DefaultRequestHeaders.UserAgent.ParseAdd("Aether-Windows");
        using var response=await http.GetAsync("https://api.github.com/repos/Reblebro/Aether/releases/latest",HttpCompletionOption.ResponseHeadersRead,token);
        response.EnsureSuccessStatusCode();
        if(response.Content.Headers.ContentLength is long length&&length>MaxMetadata)throw new InvalidDataException("Update metadata too large");
        using var stream=await response.Content.ReadAsStreamAsync(token);
        return Inspect(await ReadBounded(stream,MaxMetadata,token),installed);
    }
}
