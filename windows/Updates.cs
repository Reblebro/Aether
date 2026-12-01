using System.IO;
using System.Net.Http;
using System.Text.Json;
internal static class Updates
{
    // Read-only until a publisher signing identity and verified installer
    // activation/rollback are provisioned. Never execute an unsigned download.
    internal static async Task<string> Check(string installed)
    {
        if(!OperatingSystem.IsWindows()||System.Runtime.InteropServices.RuntimeInformation.ProcessArchitecture!=System.Runtime.InteropServices.Architecture.X64)return "Unsupported update platform";
        using var handler=new HttpClientHandler{AllowAutoRedirect=false};
        using var http=new HttpClient(handler){Timeout=TimeSpan.FromSeconds(8)};
        http.DefaultRequestHeaders.UserAgent.ParseAdd("Aether-Windows");
        using var response=await http.GetAsync("https://api.github.com/repos/Reblebro/Aether/releases/latest",HttpCompletionOption.ResponseHeadersRead);
        response.EnsureSuccessStatusCode();
        using var stream=await response.Content.ReadAsStreamAsync();using var mem=new System.IO.MemoryStream();
        var buffer=new byte[8192];int n;
        while((n=await stream.ReadAsync(buffer))>0){if(mem.Length+n>2*1024*1024)throw new InvalidDataException();mem.Write(buffer,0,n);}
        using var doc=JsonDocument.Parse(mem.ToArray());var r=doc.RootElement;
        if(r.GetProperty("draft").GetBoolean()||r.GetProperty("prerelease").GetBoolean())return "No compatible stable update";
        string tag=r.GetProperty("tag_name").GetString()??"";
        if(!System.Text.RegularExpressions.Regex.IsMatch(tag,@"^v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$")||!Version.TryParse(tag[1..],out var v)||v<=Version.Parse(installed))return "Current stable version";
        string asset="Aether-"+tag+"-Windows-x86_64.exe";
        foreach(var a in r.GetProperty("assets").EnumerateArray()){
            if(a.GetProperty("name").GetString()!=asset)continue;
            var expected="https://github.com/Reblebro/Aether/releases/download/"+tag+"/"+asset;
            if(a.GetProperty("browser_download_url").GetString()!=expected||a.GetProperty("state").GetString()!="uploaded"||!a.TryGetProperty("digest",out var digest)||digest.ValueKind!=JsonValueKind.String||!System.Text.RegularExpressions.Regex.IsMatch(digest.GetString()??"",@"^sha256:[a-f0-9]{64}$"))return "Update rejected";
            return "Windows update "+tag+" available; signed installer required";
        }
        return "No compatible Windows update";
    }
}
