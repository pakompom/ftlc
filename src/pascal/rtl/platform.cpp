// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

void Compiler::setup_platform() {
    Type* heap = type(Kind::Record, synthetic("TFPCHeapStatus"));
    heap->members = scope(&system);
    heap->members->owner = heap;
    for (auto* name : {"MaxHeapSize", "MaxHeapUsed", "CurrHeapSize", "CurrHeapUsed", "CurrHeapFree"})
        heap->fields.push_back(define(heap->members, synthetic(name), Role::Field, b.u64));
    define(&system, heap->at, Role::Type, heap);
}

String platform_unit(StringView name) {
    if (name == "ctypes") return R"pas(
unit CTypes;
interface
type
  cint8 = ShortInt; pcint8 = ^cint8;
  cuint8 = Byte; pcuint8 = ^cuint8;
  cchar = cint8; pcchar = ^cchar;
  cschar = cint8; pcschar = ^cschar;
  cuchar = cuint8; pcuchar = ^cuchar;
  cint16 = SmallInt; pcint16 = ^cint16;
  cuint16 = Word; pcuint16 = ^cuint16;
  cshort = cint16; pcshort = ^cshort;
  cushort = cuint16; pcushort = ^cushort;
  cint32 = LongInt; pcint32 = ^cint32;
  cuint32 = LongWord; pcuint32 = ^cuint32;
  cint = cint32; pcint = ^cint;
  cuint = cuint32; pcuint = ^cuint;
  csigned = cint; pcsigned = ^csigned;
  cunsigned = cuint; pcunsigned = ^cunsigned;
  cint64 = Int64; pcint64 = ^cint64;
  cuint64 = QWord; pcuint64 = ^cuint64;
  clonglong = cint64; pclonglong = ^clonglong;
  culonglong = cuint64; pculonglong = ^culonglong;
  {$IFDEF WINDOWS}
  clong = cint32; culong = cuint32;
  {$ELSE}
  clong = PtrInt; culong = PtrUInt;
  {$ENDIF}
  pclong = ^clong; pculong = ^culong;
  csize_t = PtrUInt; pcsize_t = ^csize_t;
  cbool = LongBool; pcbool = ^cbool;
  cfloat = Single; pcfloat = ^cfloat;
  cdouble = Double; pcdouble = ^cdouble;
implementation
end.
)pas";

    if (name == "unixtype") return R"pas(
unit UnixType;
interface
type
  size_t = PtrUInt; psize_t = ^size_t;
  ssize_t = PtrInt; pssize_t = ^ssize_t;
  off_t = Int64; time_t = Int64;
  pid_t = LongInt; uid_t = Cardinal; gid_t = Cardinal;
  {$IFDEF DARWIN}
  mode_t = Word;
  {$ELSE}
  mode_t = Cardinal;
  {$ENDIF}
implementation
end.
)pas";

    if (name == "baseunix") return R"pas(
unit BaseUnix;
interface
const
  O_RDONLY = 0; O_WRONLY = 1; O_RDWR = 2;
  {$IFDEF DARWIN}
  O_CREAT = $200; O_EXCL = $800; O_TRUNC = $400; O_APPEND = 8; O_NONBLOCK = 4;
  SYS_NMLN = 256;
  {$ELSE}
  O_CREAT = 64; O_EXCL = 128; O_TRUNC = 512; O_APPEND = 1024; O_NONBLOCK = 2048;
  SYS_NMLN = 65;
  {$ENDIF}
  SEEK_SET = 0; SEEK_CUR = 1; SEEK_END = 2;
type
  utsname = record
    sysname, nodename, release, version, machine: array[0..SYS_NMLN-1] of AnsiChar;
    {$IFDEF LINUX}
    domain: array[0..SYS_NMLN-1] of AnsiChar;
    {$ENDIF}
  end;
  TUtsName = utsname;
  PUtsName = ^utsname;
function FpOpen(const Path: AnsiString; Flags: Integer; Mode: Cardinal = &666): Integer; external name 'ps_fp_open';
function FpClose(Fd: Integer): Integer; external name 'ps_fp_close';
function FpRead(Fd: Integer; var Buffer; Count: PtrUInt): PtrInt; external name 'ps_fp_read';
function FpWrite(Fd: Integer; const Buffer; Count: PtrUInt): PtrInt; external name 'ps_fp_write';
function FpLSeek(Fd: Integer; Offset: Int64; Origin: Integer): Int64; external name 'ps_file_seek';
function FpUnlink(const Path: AnsiString): Integer; external name 'ps_fp_unlink';
function FpGetErrno: Integer; external name 'ps_os_error';
function FpGetPid: Integer; external name 'ps_fp_pid';
function FpUname(var Info: utsname): Integer; external name 'ps_fp_uname';
implementation
end.
)pas";

    if (name == "unix") return R"pas(
unit Unix;
interface
const
  LOCK_SH = 1; LOCK_EX = 2; LOCK_NB = 4; LOCK_UN = 8;
function FpFlock(Fd, Mode: Integer): Integer; external name 'ps_fp_flock';
implementation
end.
)pas";

    if (name == "sysctl" && target_os_macos) return R"pas(
unit SysCtl;
interface
uses UnixType;
function FpSysCtlByName(Name: PAnsiChar; Old: Pointer; OldSize: psize_t;
  NewData: Pointer; NewSize: size_t): Integer; external name 'ps_fp_sysctl';
implementation
end.
)pas";

    if (name == "vorbis") return R"pas(
unit Vorbis;
interface
uses CTypes;
type
  read_func = function(Buffer: Pointer; Size, Count: csize_t; Source: Pointer): csize_t; cdecl;
  seek_func = function(Source: Pointer; Offset: Int64; Origin: cint): cint; cdecl;
  close_func = function(Source: Pointer): cint; cdecl;
  tell_func = function(Source: Pointer): clong; cdecl;
  ov_callbacks = record
    Read: read_func;
    Seek: seek_func;
    Close: close_func;
    Tell: tell_func;
  end;
  vorbis_info = record
    version, channels: cint;
    rate, bitrate_upper, bitrate_nominal, bitrate_lower, bitrate_window: clong;
    codec_setup: Pointer;
  end;
  pvorbis_info = ^vorbis_info;

  { libvorbisfile owns the decoder state. Preserve the alignment and size of
    each embedded libogg and libvorbis record across target C data models. }
  ogg_sync_state = record
    data: Pointer;
    storage, fill, returned, unsynced, headerbytes, bodybytes: cint;
  end;
  ogg_stream_state = record
    body_data: Pointer;
    body_storage, body_fill, body_returned: clong;
    lacing_vals, granule_vals: Pointer;
    lacing_storage, lacing_fill, lacing_packet, lacing_returned: clong;
    header: array[0..281] of Byte;
    header_fill, e_o_s, b_o_s: cint;
    serialno, pageno: clong;
    packetno, granulepos: Int64;
  end;
  oggpack_buffer = record
    endbyte: clong;
    endbit: cint;
    buffer, ptr: Pointer;
    storage: clong;
  end;
  vorbis_dsp_state = record
    analysisp: cint;
    vi: pvorbis_info;
    pcm, pcmret: Pointer;
    pcm_storage, pcm_current, pcm_returned, preextrapolate, eofflag: cint;
    lW, W, nW, centerW: clong;
    granulepos, sequence, glue_bits, time_bits, floor_bits, res_bits: Int64;
    backend_state: Pointer;
  end;
  vorbis_block = record
    pcm: Pointer;
    opb: oggpack_buffer;
    lW, W, nW: clong;
    pcmend, mode, eofflag: cint;
    granulepos, sequence: Int64;
    vd, localstore: Pointer;
    localtop, localalloc, totaluse: clong;
    reap: Pointer;
    glue_bits, time_bits, floor_bits, res_bits: clong;
    internal: Pointer;
  end;
  OggVorbis_File = record
    datasource: Pointer;
    seekable: cint;
    offset, end_: Int64;
    oy: ogg_sync_state;
    links: cint;
    offsets, dataoffsets, serialnos, pcmlengths: Pointer;
    vi: pvorbis_info;
    vc: Pointer;
    pcm_offset: Int64;
    ready_state: cint;
    current_serialno: clong;
    current_link: cint;
    bittrack, samptrack: cdouble;
    os: ogg_stream_state;
    vd: vorbis_dsp_state;
    vb: vorbis_block;
    callbacks: ov_callbacks;
  end;
  POggVorbis_File = ^OggVorbis_File;
function ov_clear(var State: OggVorbis_File): cint; cdecl; external 'vorbisfile';
function ov_open_callbacks(Source: Pointer; var State: OggVorbis_File;
  Initial: Pointer; Count: clong; Callbacks: ov_callbacks): cint; cdecl; external 'vorbisfile';
function ov_info(var State: OggVorbis_File; Link: cint): pvorbis_info; cdecl; external 'vorbisfile';
function ov_read(var State: OggVorbis_File; Buffer: Pointer; Count: cint; BigEndian: cbool;
  Width: cint; SignedSamples: cbool; Bitstream: pcint): clong; cdecl; external 'vorbisfile';
implementation
end.
)pas";

    return {};
}

} // namespace Ftl::Pascal
