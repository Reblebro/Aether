using System.IO;
using System.Text.Json;
internal sealed record Snapshot(string[] Tabs,int Selected,string[] Bookmarks,string[] History);
internal sealed class Session
{
    private readonly string path;
    internal Snapshot Data {get; private set;}=new([],0,[],[]);
    internal Session(string root){path=Path.Combine(root,"session.json");}
    internal void Load()
    {
        try{
            if(!File.Exists(path)||new FileInfo(path).Length>16*1024*1024)return;
            var raw=JsonSerializer.Deserialize<Snapshot>(File.ReadAllText(path));
            if(raw is null)return;
            Data=new(Filter(raw.Tabs,500),Math.Clamp(raw.Selected,0,499),Filter(raw.Bookmarks,500),Filter(raw.History,1000));
        }catch(Exception e) when(e is IOException or JsonException or UnauthorizedAccessException or ArgumentException){}
    }
    private static string[] Filter(string[]? urls,int max)=>(urls??[]).Where(Policy.Persistable).Take(max).ToArray();
    internal void Visit(string url){if(Policy.Persistable(url))Data=Data with {History=Data.History.Where(x=>x!=url).Prepend(url).Take(1000).ToArray()};}
    internal void Bookmark(string url){if(Policy.Persistable(url)&&!Data.Bookmarks.Contains(url))Data=Data with {Bookmarks=Data.Bookmarks.Append(url).Take(500).ToArray()};}
    internal void Save(IEnumerable<string> urls,int selected)
    {
        Data=Data with {Tabs=Filter(urls.ToArray(),500),Selected=selected};
        var temp=path+"."+Guid.NewGuid().ToString("N")+".tmp";
        try{
            using(var stream=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
                JsonSerializer.Serialize(stream,Data);stream.Flush(true);
            }
            File.Move(temp,path,true);
        }finally{if(File.Exists(temp))File.Delete(temp);}
    }
}
