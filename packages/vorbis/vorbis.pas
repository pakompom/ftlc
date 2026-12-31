unit Vorbis;
{$mode delphi}
{$packrecords c}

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
