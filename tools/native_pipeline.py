#!/usr/bin/env python3
"""Native GStreamer visible-sink experiment, not a browser replacement.
Both paths decode audio to a synchronized null sink, not an audible A/V test."""
import argparse,json,os,pathlib,resource,time
from photon_diagnostics import inventory
P=pathlib.Path
def elements(bin,Gst):
    it=bin.iterate_recurse();out=[]
    while True:
        state,obj=it.next()
        if state==Gst.IteratorResult.OK:out.append(obj)
        elif state==Gst.IteratorResult.RESYNC:it.resync();out=[]
        else:return out
def caps_at(el,pad):
    p=el.get_static_pad(pad);c=p.get_current_caps() if p else None
    if not c:return None
    st=c.get_structure(0)
    return {"type":st.get_name(),"format":st.get_string("format"),"width":st.get_value("width") if st.has_field("width") else None,"height":st.get_value("height") if st.has_field("height") else None,"memory_features":c.get_features(0).to_string()}
def cpu_seconds():
    u=resource.getrusage(resource.RUSAGE_SELF);return u.ru_utime+u.ru_stime
def trial(clip,sink_name,seconds,expected):
    import gi
    gi.require_version("Gst","1.0");gi.require_version("GstVideo","1.0");gi.require_version("Gtk","3.0");gi.require_version("GdkX11","3.0")
    from gi.repository import Gst,GstVideo,Gtk,GdkX11
    Gst.init(None)
    row={"sink_requested":sink_name,"status":"failed","samples":[],"audio_output":"synchronized null sink"}
    pipeline=Gst.ElementFactory.make("playbin","photon")
    sink=Gst.ElementFactory.make(sink_name,"visible_video")
    audio=Gst.ElementFactory.make("fakesink","silent_audio")
    if not all((pipeline,sink,audio)):return dict(row,error="required native element unavailable")
    window=Gtk.Window(title="Photon native pipeline");window.set_default_size(800,420)
    area=Gtk.DrawingArea();window.add(area);window.show_all()
    while Gtk.events_pending():Gtk.main_iteration_do(False)
    try:
        if not isinstance(area.get_window(),GdkX11.X11Window):raise RuntimeError("native X11 window unavailable")
        GstVideo.VideoOverlay.set_window_handle(sink,area.get_window().get_xid())
        sink.set_property("sync",True);audio.set_property("sync",True)
        if sink.find_property("force-aspect-ratio"):sink.set_property("force-aspect-ratio",True)
        pipeline.set_property("uri",clip.resolve().as_uri());pipeline.set_property("video-sink",sink);pipeline.set_property("audio-sink",audio)
        bus=pipeline.get_bus();pipeline.set_state(Gst.State.PLAYING)
        def pump():
            while Gtk.events_pending():Gtk.main_iteration_do(False)
            while True:
                msg=bus.pop()
                if not msg:break
                if msg.type==Gst.MessageType.ERROR:
                    err,_=msg.parse_error();raise RuntimeError("GStreamer error code "+str(err.code))
                if msg.type==Gst.MessageType.EOS:raise RuntimeError("unexpected end of stream")
        def position():
            ok,n=pipeline.query_position(Gst.Format.TIME)
            return n/Gst.SECOND if ok else None
        def sink_stats():
            candidates=[sink]+(elements(sink,Gst) if isinstance(sink,Gst.Bin) else [])
            values=[]
            for item in candidates:
                if not item.find_property("stats"):continue
                s=item.get_property("stats")
                if s and s.has_field("rendered") and s.has_field("dropped"):
                    values.append((int(s.get_value("rendered")),int(s.get_value("dropped")),item.get_factory().get_name()))
            return max(values,default=None)
        start=time.monotonic()
        while time.monotonic()-start<20:
            pump();pos=position()
            if pos is not None and pos>=5:break
            time.sleep(.015)
        else:raise RuntimeError("playback did not advance")
        row["startup_to_5s_wall"]=time.monotonic()-start
        dec=[]
        for item in elements(pipeline,Gst):
            fac=item.get_factory()
            if fac and "Decoder" in (fac.get_metadata("klass") or ""):
                cap=caps_at(item,"src")
                if cap:dec.append({"factory":fac.get_name(),"class":fac.get_metadata("klass"),"output":cap})
        row["negotiated_decoders"]=dec;row["sink_input"]=caps_at(sink,"sink")
        if not any(x["output"]["type"]=="video/x-raw" and (x["output"]["width"],x["output"]["height"])==expected for x in dec):raise RuntimeError("decoder caps do not prove requested dimensions")
        start_stats=sink_stats();start_pos=position();start_cpu=cpu_seconds();start_wall=time.monotonic();prev_cpu=start_cpu;prev_wall=start_wall
        if not start_stats:raise RuntimeError("visible sink frame stats unavailable")
        while time.monotonic()-start_wall<seconds:
            pump();now=time.monotonic()
            if now-prev_wall>=1:
                used=cpu_seconds();row["samples"].append({"cpu_one_core":100*(used-prev_cpu)/(now-prev_wall),"position":position()});prev_cpu=used;prev_wall=now
            time.sleep(.015)
        end_stats=sink_stats();end_pos=position();elapsed=time.monotonic()-start_wall
        if not end_stats or end_stats[2]!=start_stats[2]:raise RuntimeError("visible sink stats changed identity")
        frames=end_stats[0]-start_stats[0];drops=end_stats[1]-start_stats[1]
        row.update(position_delta=end_pos-start_pos,rendered=frames,dropped=drops,stats_factory=end_stats[2],cpu_one_core=100*(cpu_seconds()-start_cpu)/elapsed,wall_seconds=elapsed)
        row["cpu_machine"]=row["cpu_one_core"]/os.cpu_count()
        if frames<1 or drops<0 or drops/(frames+drops)>=.01 or row["position_delta"]<seconds-1.5:raise RuntimeError("playback progress or frame quality gate")
        row["status"]="passed"
    except (RuntimeError,TypeError,ValueError,AttributeError) as exc:row["error"]=str(exc)[:180]
    finally:pipeline.set_state(Gst.State.NULL);window.destroy()
    return row
def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("--clip",required=True);ap.add_argument("--width",type=int,required=True);ap.add_argument("--height",type=int,required=True);ap.add_argument("--repeats",type=int,choices=(1,3,5),default=3);ap.add_argument("--seconds",type=int,choices=(20,30,60),default=30);ap.add_argument("--output",default="native-pipeline.json");args=ap.parse_args()
    if os.getuid()==0 or not os.environ.get("DISPLAY"):ap.error("ordinary user and X11 display required")
    clip=P(args.clip)
    if not clip.is_file():ap.error("local fixture required")
    report={"scope":"native GStreamer visible sink, not browser; no actual audio device or GPU counters. Negotiated decoder and caps are native pipeline evidence only.","inventory":inventory(),"trials":[]}
    for i in range(args.repeats):
        names=["ximagesink","glimagesink"]
        if i%2:names.reverse()
        for name in names:
            row=trial(clip,name,args.seconds,(args.width,args.height));row["repeat"]=i+1;report["trials"].append(row)
            P(args.output).write_text(json.dumps(report,indent=2)+"\n")
            print(name,i+1,row["status"],row.get("error",""),row.get("cpu_one_core"),row.get("negotiated_decoders"),flush=True)
    return int(any(x["status"]!="passed" for x in report["trials"]))
if __name__=="__main__":raise SystemExit(main())
