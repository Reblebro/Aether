#!/usr/bin/env python3
"""Decode a local audio/video fixture through the system GStreamer runtime.
This is a decoder-only witness, NOT WebKit, GPU usage, physical presentation,
real audio output or a browser benchmark. No settings, ranks or drivers changed.
"""
import argparse
import ctypes as C
import ctypes.util
import hashlib
import json
import math
from pathlib import Path
import time


class Value(C.Structure):
    _fields_ = [('type', C.c_size_t), ('data', C.c_uint64 * 2)]


class Error(C.Structure):
    _fields_ = [('domain', C.c_uint32), ('code', C.c_int), ('message', C.c_char_p)]


def bind(lib, name, result, *args):
    f = getattr(lib, name)
    f.restype, f.argtypes = result, args
    return f


def library(name):
    path = ctypes.util.find_library(name)
    if not path:
        raise RuntimeError(f'missing runtime: {name}')
    return C.CDLL(path)


def decode(path, timeout=30):
    if not math.isfinite(timeout) or timeout <= 0 or timeout > 300:
        raise ValueError('timeout must be 0 < seconds <= 300')
    if C.sizeof(C.c_void_p) != 8:
        raise RuntimeError('64-bit GValue ABI required')
    path = Path(path).resolve(strict=True)
    if not path.is_file():
        raise ValueError('local regular file required')
    gst, obj, glib = (library(n) for n in ('gstreamer-1.0', 'gobject-2.0', 'glib-2.0'))
    p, s, i, u, v = C.c_void_p, C.c_char_p, C.c_int, C.c_uint64, C.POINTER(Value)
    def g(name, result, *args):
        return bind(gst, 'gst_' + name, result, *args)
    free = bind(glib, 'g_free', None, p)
    error_free = bind(glib, 'g_error_free', None, p)
    unref = g('object_unref', None, p)
    mini_unref = g('mini_object_unref', None, p)
    set_state = g('element_set_state', i, p, i)
    err = C.POINTER(Error)()
    if not g('init_check', i, p, p, C.POINTER(C.POINTER(Error)))(None, None, C.byref(err)):
        msg = err.contents.message.decode(errors='replace') if err else 'initialization failed'
        if err: error_free(err)
        raise RuntimeError(msg)
    # Both branches must actually negotiate and deliver buffers. URI is escaped by pathlib.
    pipeline = ('uridecodebin name=d uri="' + path.as_uri() + '" '
                'd. ! video/x-raw ! queue ! fakesink name=video sync=false '
                'd. ! audio/x-raw ! queue ! fakesink name=audio sync=false')
    pipe = g('parse_launch', p, s, C.POINTER(C.POINTER(Error)))(pipeline.encode(), C.byref(err))
    if err or not pipe:
        msg = err.contents.message.decode(errors='replace') if err else 'parse failed'
        if err: error_free(err)
        if pipe: unref(pipe)
        raise RuntimeError(msg)
    bus = None
    try:
        bus = g('element_get_bus', p, p)(pipe)
        start, cpu = time.monotonic(), time.process_time()
        if set_state(pipe, 4) == 0:
            raise RuntimeError('pipeline refused PLAYING')
        message = g('bus_timed_pop_filtered', p, p, u, i)(bus, int(timeout * 1e9), 3)
        elapsed, cpu = time.monotonic() - start, time.process_time() - cpu
        if not message:
            raise RuntimeError('decode deadline exceeded')
        try:
            # Only EOS and ERROR can be returned; ERROR has a message structure.
            if g('message_get_structure', p, p)(message):
                debug = p(); failure = C.POINTER(Error)()
                g('message_parse_error', None, p, C.POINTER(C.POINTER(Error)), C.POINTER(p))(message, C.byref(failure), C.byref(debug))
                msg = failure.contents.message.decode(errors='replace') if failure else 'decode error'
                if failure: error_free(failure)
                if debug: free(debug)
                raise RuntimeError(msg)
        finally:
            mini_unref(message)
        elements = []
        iterator = g('bin_iterate_recurse', p, p)(pipe)
        if not iterator:
            raise RuntimeError('no element iterator')
        value = Value()
        get_object = bind(obj, 'g_value_get_object', p, v)
        unset = bind(obj, 'g_value_unset', None, v)
        reset = bind(obj, 'g_value_reset', p, v)
        try:
            for _ in range(4096):
                result = g('iterator_next', i, p, v)(iterator, C.byref(value))
                if result == 0: break  # DONE
                if result != 1: raise RuntimeError('pipeline topology changed or iteration failed')
                element = get_object(C.byref(value))
                factory = g('element_get_factory', p, p)(element)
                if factory:
                    name = g('object_get_name', p, p)(factory)
                    klass = g('element_factory_get_metadata', s, p, s)(factory, b'klass')
                    try:
                        if name and klass and b'Decoder' in klass:
                            elements.append({'factory': C.string_at(name).decode(), 'class': klass.decode()})
                    finally:
                        if name: free(name)
                reset(C.byref(value))
            else: raise RuntimeError('element iterator bound exceeded')
        finally:
            if value.type: unset(C.byref(value))
            g('iterator_free', None, p)(iterator)
        sinks = {}
        for label in ('video', 'audio'):
            sink = g('bin_get_by_name', p, p, s)(pipe, label.encode())
            if not sink: raise RuntimeError('missing sink ' + label)
            pad = caps = stats = None
            try:
                pad = g('element_get_static_pad', p, p, s)(sink, b'sink')
                caps = g('pad_get_current_caps', p, p)(pad) if pad else None
                if not caps: raise RuntimeError('missing negotiated caps ' + label)
                raw = g('caps_to_string', p, p)(caps)
                if not raw: raise RuntimeError('missing caps string')
                try: description = C.string_at(raw).decode()
                finally: free(raw)
                stats = p()
                get = bind(obj, 'g_object_get', None, p, s)
                get(sink, b'stats', C.byref(stats), p())
                count, dropped = u(), u()
                uint64 = g('structure_get_uint64', i, p, s, C.POINTER(u))
                if not stats or not uint64(stats, b'rendered', C.byref(count)) or not uint64(stats, b'dropped', C.byref(dropped)) or not count.value:
                    raise RuntimeError('no buffer accounting ' + label)
                sinks[label] = dict(caps=description, rendered_buffers=count.value, dropped_buffers=dropped.value)
            finally:
                if stats: g('structure_free', None, p)(stats)
                if caps: mini_unref(caps)
                if pad: unref(pad)
                unref(sink)
        if not all(any('Codec/Decoder/' + kind in e['class'] for e in elements) for kind in ('Video', 'Audio')):
            raise RuntimeError('concrete video/audio decoder factory witness unavailable')
        with path.open('rb') as fixture:
            digest = hashlib.file_digest(fixture, 'sha256').hexdigest()
        version = g('version_string', p)()
        try: runtime = C.string_at(version).decode()
        finally: free(version)
        return dict(status='passed', fixture_sha256=digest, gstreamer_version=runtime,
                    gstreamer=list(sorted(elements, key=lambda e: e['factory'])), sinks=sinks,
                    wall_seconds=elapsed, process_cpu_seconds=cpu, scope='unsynchronized local decode to fakesinks; not browser playback, hardware usage, audible audio or display performance')
    finally:
        set_state(pipe, 1)
        if bus: unref(bus)
        unref(pipe)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('fixture', type=Path)
    parser.add_argument('--timeout', type=float, default=30)
    args = parser.parse_args()
    try: result = decode(args.fixture, args.timeout)
    except (OSError, ValueError, RuntimeError) as exc:
        print(json.dumps(dict(status='failed', error=str(exc))))
        return 1
    print(json.dumps(result, indent=2))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
