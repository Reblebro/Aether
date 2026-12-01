using System.IO;
using System.Text.Json;
internal sealed record Snapshot(string[] Tabs,int Selected,string[] Bookmarks,string[] History);
internal sealed class Session
{
    private readonly string path;
    internal Snapshot Data {get; private set;}=new([],0,[],[]);
    internal Session(string root){path=Path.Combine(root,"session.json");}
    private static Snapshot? Read(string file)
    {
        try{
            if(!File.Exists(file)||new FileInfo(file).Length>16*1024*1024)return null;
            var raw=JsonSerializer.Deserialize<Snapshot>(File.ReadAllText(file));
            if(raw?.Tabs is null||raw.Tabs.Length>500||raw.Tabs.Any(x=>x is null||x!=""&&!Policy.Persistable(x)))return null;
            return new(raw.Tabs,Math.Clamp(raw.Selected,0,Math.Max(0,raw.Tabs.Length-1)),Filter(raw.Bookmarks,500),Filter(raw.History,1000));
        }catch(Exception e) when(e is IOException or JsonException or UnauthorizedAccessException or ArgumentException){return null;}
    }
    internal void Load()=>Data=Read(path)??Read(path+".previous")??new([],0,[],[]);
    private static string[] Filter(string[]? urls,int max)=>(urls??[]).Where(Policy.Persistable).Take(max).ToArray();
    internal void Visit(string url){if(Policy.Persistable(url))Data=Data with {History=Data.History.Where(x=>x!=url).Prepend(url).Take(1000).ToArray()};}
    internal void Bookmark(string url){if(Policy.Persistable(url)&&!Data.Bookmarks.Contains(url))Data=Data with {Bookmarks=Data.Bookmarks.Append(url).Take(500).ToArray()};}
    internal void Save(IEnumerable<string> urls,int selected)
    {
        var slots=urls.Take(500).Select(x=>Policy.Persistable(x)?x:"").ToArray();
        var next=Data with {Tabs=slots,Selected=Math.Clamp(selected,0,Math.Max(0,slots.Length-1))};
        var temp=path+"."+Guid.NewGuid().ToString("N")+".tmp";
        try{
            using(var stream=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
                JsonSerializer.Serialize(stream,next);stream.Flush(true);
            }
            if(File.Exists(path)&&Read(path)!=null)File.Replace(temp,path,path+".previous",true);
            else File.Move(temp,path,true);
            Data=next;
        }finally{if(File.Exists(temp))File.Delete(temp);}
    }
}
