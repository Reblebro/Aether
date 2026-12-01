using System.Text;
using System.Text.Json;
using System.IO;
using System.Threading;
static void Require(bool ok,string name){if(!ok)throw new Exception(name);Console.WriteLine("PASS "+name);}
const string installed="0.3.3";
var asset=new Dictionary<string,object?>{{"name","Aether-v0.3.4-Windows-x86_64.exe"},{"browser_download_url","https://github.com/Reblebro/Aether/releases/download/v0.3.4/Aether-v0.3.4-Windows-x86_64.exe"},{"state","uploaded"},{"size",123L},{"digest","sha256:"+new string('a',64)}};
byte[] Meta(object[] assets,bool preview=false,string tag="v0.3.4")=>JsonSerializer.SerializeToUtf8Bytes(new {draft=false,prerelease=preview,tag_name=tag,assets});
Require(Updates.Inspect(Meta(new[]{asset}),installed).Contains("signed installer required"),"valid discovery only");
Require(Updates.Inspect(Meta(new[]{asset,asset}),installed)=="Update rejected","ambiguous asset");
Require(Updates.Inspect(Meta(Array.Empty<object>()),installed)=="No compatible Windows update","Linux-only stable");
Require(Updates.Inspect(Meta(new[]{asset},true),installed)=="No compatible stable update","preview rejected");
Require(Updates.Inspect(Meta(new[]{asset},tag:"v0.3.2"),installed)=="Current stable version","downgrade blocked");
Require(Updates.Inspect(Meta(new[]{asset},tag:"v0.3.4\n"),installed)=="Update rejected","strict tag");
foreach(var size in new long[]{0,-1,Updates.MaxInstaller+1}){asset["size"]=size;Require(Updates.Inspect(Meta(new[]{asset}),installed)=="Update rejected","invalid asset size "+size);}
asset["size"]=123L;asset["digest"]=null;Require(Updates.Inspect(Meta(new[]{asset}),installed)=="Update rejected","missing digest");
using(var stream=new MemoryStream(new byte[17])){try{await Updates.ReadBounded(stream,16,default);throw new Exception("oversize accepted");}catch(InvalidDataException){Console.WriteLine("PASS bounded body");}}
using(var cancel=new CancellationTokenSource()){cancel.CancelAfter(30);try{await Updates.ReadBounded(new StalledStream(),100,cancel.Token);throw new Exception("stalled body accepted");}catch(OperationCanceledException){Console.WriteLine("PASS stalled body cancellation");}}
sealed class StalledStream:MemoryStream{public override async ValueTask<int> ReadAsync(Memory<byte> buffer,CancellationToken cancellationToken=default){await Task.Delay(Timeout.Infinite,cancellationToken);return 0;}}
