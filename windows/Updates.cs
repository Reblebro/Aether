using System.IO;
using System.Net;
using System.Net.Http;
using System.Diagnostics;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.RegularExpressions;
internal static class Updates
{
    // Existing unsigned clients cannot establish a publisher trust anchor.
    // Signed staging stays separate from the user-approved install handoff.
    internal const int MaxMetadata=2*1024*1024;
    internal const long MaxInstaller=256L*1024*1024;
    internal sealed record Asset(string Tag,Uri Url,long Length,string Digest);
    internal sealed record Ready(Asset Asset,string Installer,string Publisher);
    internal sealed record Result(string Message,Ready? Update=null);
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
    internal static Asset? Select(byte[] data,string installed,out string message)
    {
        message="Update rejected";
        try{
            if(data.Length>MaxMetadata)return null;
            using var doc=JsonDocument.Parse(data);var r=doc.RootElement;
            if(r.GetProperty("draft").GetBoolean()||r.GetProperty("prerelease").GetBoolean()){message="No compatible stable update";return null;}
            string tag=r.GetProperty("tag_name").GetString()??"";
            if(!Regex.IsMatch(tag,@"\Av(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\z")||!Version.TryParse(tag[1..],out var v))return null;
            if(v<=Version.Parse(installed)){message="Current stable version";return null;}
            string asset="Aether-"+tag+"-Windows-x86_64.exe";
            var matches=r.GetProperty("assets").EnumerateArray().Where(a=>a.GetProperty("name").GetString()==asset).ToArray();
            if(matches.Length==0){message="No compatible Windows update";return null;}
            if(matches.Length!=1)return null;
            var a=matches[0];var expected="https://github.com/Reblebro/Aether/releases/download/"+tag+"/"+asset;
            if(a.GetProperty("browser_download_url").GetString()!=expected||a.GetProperty("state").GetString()!="uploaded"||!a.TryGetProperty("digest",out var digest)||digest.ValueKind!=JsonValueKind.String||!Regex.IsMatch(digest.GetString()??"",@"\Asha256:[a-f0-9]{64}\z")||!a.TryGetProperty("size",out var size)||!size.TryGetInt64(out var length)||length<1||length>MaxInstaller)return null;
            message="Windows update "+tag+" available; signed installer required";
            return new Asset(tag,new Uri(expected),length,digest.GetString()![7..]);
        }catch(Exception e) when(e is JsonException or InvalidOperationException or KeyNotFoundException or FormatException or ArgumentException or OverflowException){return null;}
    }
    internal static string Inspect(byte[] data,string installed){Select(data,installed,out var message);return message;}
    internal static bool AllowedAssetUrl(Uri url)=>url.IsAbsoluteUri&&url.Scheme=="https"&&url.IsDefaultPort&&url.UserInfo.Length==0&&url.Fragment.Length==0&&(url.IdnHost is "github.com" or "release-assets.githubusercontent.com" or "objects.githubusercontent.com");
    internal static async Task VerifyCopy(Stream input,Stream output,Asset asset,CancellationToken token)
    {
        if(asset.Length<1||asset.Length>MaxInstaller||!Regex.IsMatch(asset.Digest,@"\A[a-f0-9]{64}\z"))throw new InvalidDataException("Invalid asset identity");
        using var hash=IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
        var buf=new byte[65536];long total=0;int count;
        while((count=await input.ReadAsync(buf.AsMemory(),token))>0){
            total+=count;if(total>asset.Length)throw new InvalidDataException("Unexpected asset size");
            hash.AppendData(buf,0,count);await output.WriteAsync(buf.AsMemory(0,count),token);
        }
        if(total!=asset.Length||!Convert.ToHexString(hash.GetHashAndReset()).Equals(asset.Digest,StringComparison.OrdinalIgnoreCase))throw new InvalidDataException("Asset integrity mismatch");
    }
    private static void SafeDirectory(string path)
    {
        Directory.CreateDirectory(path);
        if((File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0)throw new IOException("Unsafe update directory");
    }
    private static async Task<HttpResponseMessage> GetAsset(HttpClient http,Uri url,CancellationToken token)
    {
        for(int i=0;i<=4;i++){
            if(!AllowedAssetUrl(url))throw new InvalidDataException("Unapproved asset redirect");
            var response=await http.GetAsync(url,HttpCompletionOption.ResponseHeadersRead,token);
            if((int)response.StatusCode is 301 or 302 or 303 or 307 or 308){
                var next=response.Headers.Location;response.Dispose();
                if(next is null)throw new InvalidDataException("Missing asset redirect");
                url=next.IsAbsoluteUri?next:new Uri(url,next);continue;
            }
            if(!response.IsSuccessStatusCode){response.Dispose();throw new HttpRequestException("Asset unavailable");}
            return response;
        }
        throw new InvalidDataException("Too many asset redirects");
    }
    // Get-AuthenticodeSignature performs Windows trust verification. Pin the
    // verified signer certificate of the running installed executable, not
    // a self-declared subject or a certificate provided by the download.
    internal static async Task<string?> TrustedSigner(string path,CancellationToken token)
    {
        if(!OperatingSystem.IsWindows())return null;
        string powershell=Path.Combine(Environment.SystemDirectory,"WindowsPowerShell","v1.0","powershell.exe");
        var info=new ProcessStartInfo(powershell){UseShellExecute=false,RedirectStandardOutput=true,RedirectStandardError=true,CreateNoWindow=true};
        foreach(var s in new[]{"-NoLogo","-NoProfile","-NonInteractive","-Command","$ErrorActionPreference='Stop'; $s=Get-AuthenticodeSignature -LiteralPath $env:AETHER_SIGNATURE_PATH; if($s.Status -ne 'Valid' -or $null -eq $s.SignerCertificate){exit 2}; $h=[Security.Cryptography.SHA256]::Create(); try{[BitConverter]::ToString($h.ComputeHash($s.SignerCertificate.RawData)).Replace('-','').ToLowerInvariant()}finally{$h.Dispose()}"})info.ArgumentList.Add(s);
        info.Environment["AETHER_SIGNATURE_PATH"]=Path.GetFullPath(path);
        using var p=Process.Start(info)??throw new IOException("Signature verifier unavailable");
        try{
            var stdout=p.StandardOutput.ReadToEndAsync(token);var stderr=p.StandardError.ReadToEndAsync(token);
            await p.WaitForExitAsync(token);var result=(await stdout).Trim();await stderr;
            return p.ExitCode==0&&Regex.IsMatch(result,@"\A[a-f0-9]{64}\z")?result:null;
        }finally{if(!p.HasExited){p.Kill(true);await p.WaitForExitAsync(CancellationToken.None);}}
    }
    internal static async Task<string> StageVerified(string directory,Asset asset,Stream input,string? expectedSigner,Func<string,CancellationToken,Task<string?>> verifySigner,CancellationToken token)
    {
        if(expectedSigner is null||!Regex.IsMatch(expectedSigner,@"\A[a-f0-9]{64}\z"))throw new InvalidDataException("Trusted installed publisher required");
        if(!Regex.IsMatch(asset.Tag,@"\Av(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\.(0|[1-9][0-9]{0,5})\z")||!Regex.IsMatch(asset.Digest,@"\A[a-f0-9]{64}\z"))throw new InvalidDataException("Invalid staged identity");
        SafeDirectory(directory);
        string target=Path.Combine(directory,"Aether-"+asset.Tag+"-"+asset.Digest+".exe");
        if(File.Exists(target))throw new IOException("Staged asset already exists; use verified existing slot");
        string temp=Path.Combine(directory,".incoming-"+Guid.NewGuid().ToString("N")+".exe");
        try{
            using(var output=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None,65536,FileOptions.Asynchronous)){
                await VerifyCopy(input,output,asset,token);output.Flush(true);
            }
            if(await verifySigner(temp,token)!=expectedSigner)throw new InvalidDataException("Untrusted installer publisher");
            // Check bytes after the signature probe before exposing the slot.
            using(var f=new FileStream(temp,FileMode.Open,FileAccess.Read,FileShare.Read))
                await VerifyCopy(f,Stream.Null,asset,token);
            File.Move(temp,target,false);
            return target;
        }finally{File.Delete(temp);}
    }
    private static async Task<bool> ExistingVerified(string target,Asset asset,string signer,CancellationToken token)
    {
        if(!File.Exists(target))return false;
        if((File.GetAttributes(target)&FileAttributes.ReparsePoint)!=0)throw new IOException("Unsafe staged installer");
        using(var f=new FileStream(target,FileMode.Open,FileAccess.Read,FileShare.Read))
            await VerifyCopy(f,Stream.Null,asset,token);
        if(await TrustedSigner(target,token)!=signer)throw new InvalidDataException("Untrusted staged publisher");
        return true;
    }
    internal static async Task<Result> Check(string installed,bool prepare,CancellationToken cancellation=default)
    {
        if(!OperatingSystem.IsWindows()||System.Runtime.InteropServices.RuntimeInformation.ProcessArchitecture!=System.Runtime.InteropServices.Architecture.X64)return new("Unsupported update platform");
        using var deadline=CancellationTokenSource.CreateLinkedTokenSource(cancellation);
        deadline.CancelAfter(TimeSpan.FromSeconds(8));var token=deadline.Token;
        using var handler=new HttpClientHandler{AllowAutoRedirect=false};
        using var http=new HttpClient(handler){Timeout=Timeout.InfiniteTimeSpan};
        http.DefaultRequestHeaders.UserAgent.ParseAdd("Aether-Windows");
        Asset? asset;string message;
        using(var response=await http.GetAsync("https://api.github.com/repos/Reblebro/Aether/releases/latest",HttpCompletionOption.ResponseHeadersRead,token)){
            response.EnsureSuccessStatusCode();
            if(response.Content.Headers.ContentLength is long length&&length>MaxMetadata)throw new InvalidDataException("Update metadata too large");
            using var stream=await response.Content.ReadAsStreamAsync(token);
            asset=Select(await ReadBounded(stream,MaxMetadata,token),installed,out message);
        }
        if(asset is null||!prepare)return new(message);
        // Never fetch or stage an executable for an unsigned installed client.
        deadline.CancelAfter(TimeSpan.FromSeconds(120));
        var signer=Environment.ProcessPath is string exe?await TrustedSigner(exe,token):null;
        if(signer is null)return new("One-click updates need a signed Aether install. This copy updates manually.");
        string root=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Aether");
        SafeDirectory(root);
        string directory=Path.Combine(root,"update-stage");SafeDirectory(directory);
        string target=Path.Combine(directory,"Aether-"+asset.Tag+"-"+asset.Digest+".exe");
        if(!await ExistingVerified(target,asset,signer,token)){
            using var response=await GetAsset(http,asset.Url,token);
            if(response.Content.Headers.ContentLength is long length&&length!=asset.Length)throw new InvalidDataException("Asset length mismatch");
            using var stream=await response.Content.ReadAsStreamAsync(token);
            await StageVerified(directory,asset,stream,signer,TrustedSigner,token);
        }
        return new("Verified Windows update "+asset.Tag+" is ready",new(asset,target,signer));
    }
}
