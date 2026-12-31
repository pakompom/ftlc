unit BaseUnix;
interface
uses UnixType;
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
  timeval = UnixType.timeval;
  TTimeVal = timeval;
  PTimeVal = UnixType.PTimeVal;
  timezone = record
    tz_minuteswest, tz_dsttime: LongInt;
  end;
  TTimeZone = timezone;
  PTimeZone = ^timezone;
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
