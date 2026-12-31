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
  S_IFMT = &170000; S_IFREG = &100000; S_IFDIR = &40000; S_IFLNK = &120000;
  FD_MAXFDSET = 1024;
type
  {$IFDEF DARWIN}
  TFDSetEl = Cardinal;
  {$ELSE}
  TFDSetEl = PtrUInt;
  {$ENDIF}
const
  BitsInWord = SizeOf(TFDSetEl) * 8;
type
  TFDSet = array[0..FD_MAXFDSET div BitsInWord - 1] of TFDSetEl;
  PFDSet = ^TFDSet;
  TMode = UnixType.mode_t;
  Stat = record
    {$IFDEF DARWIN}
    st_dev: LongInt;
    st_mode, st_nlink: Word;
    st_ino: QWord;
    st_uid, st_gid: Cardinal;
    st_rdev: LongInt;
    st_atime, st_atimensec, st_mtime, st_mtimensec, st_ctime, st_ctimensec: Int64;
    st_birthtime, st_birthtimensec, st_size, st_blocks: Int64;
    st_blksize, st_flags, st_gen, st_lspare: Cardinal;
    st_qspare: array[0..1] of Int64;
    {$ELSE}
    st_dev, st_ino: QWord;
    {$IFDEF CPUX86_64}
    st_nlink: QWord;
    st_mode, st_uid, st_gid: Cardinal;
    st_rdev: QWord;
    st_size, st_blksize: Int64;
    {$ELSE}
    st_mode, st_nlink, st_uid, st_gid: Cardinal;
    st_rdev, pad1: QWord;
    st_size: Int64;
    st_blksize: LongInt;
    {$ENDIF}
    st_blocks: Int64;
    st_atime, st_atime_nsec, st_mtime, st_mtime_nsec, st_ctime, st_ctime_nsec: Int64;
    {$IFDEF CPUX86_64}
    reserved: array[0..2] of QWord;
    {$ELSE}
    reserved: QWord;
    {$ENDIF}
    {$ENDIF}
  end;
  TStat = Stat;
  PStat = ^Stat;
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
function FpSymLink(Target, LinkName: PAnsiChar): Integer; external name 'ps_fp_symlink';
function FpChmod(const Path: RawByteString; Mode: TMode): Integer; external name 'ps_fp_chmod';
function FpUnlink(const Path: AnsiString): Integer; external name 'ps_fp_unlink';
function FpGetErrno: Integer; external name 'ps_os_error';
function FpGetPid: Integer; external name 'ps_fp_pid';
function FpUname(var Info: utsname): Integer; external name 'ps_fp_uname';
function FpStat(const Path: RawByteString; var Info: Stat): Integer; external name 'ps_fp_stat';
function FpLStat(const Path: RawByteString; Info: PStat): Integer; overload; external name 'ps_fp_lstat';
function FpLStat(const Path: RawByteString; var Info: Stat): Integer; overload; inline;
function FpFStat(Fd: Integer; var Info: Stat): Integer; external name 'ps_fp_fstat';
function FpS_ISREG(Mode: TMode): Boolean; inline;
function FpS_ISDIR(Mode: TMode): Boolean; inline;
function FpS_ISLNK(Mode: TMode): Boolean; inline;
function FpReadLink(Name, Buffer: PAnsiChar; Count: PtrUInt): Integer; overload; external name 'ps_fp_readlink';
function FpReadLink(const Name: RawByteString): RawByteString; overload;
function FpFD_ZERO(out Fds: TFDSet): Integer; inline;
function FpFDFillSet(var Fds: TFDSet): Integer; inline;
function FpFD_SET(Fd: Integer; var Fds: TFDSet): Integer; inline;
function FpFD_CLR(Fd: Integer; var Fds: TFDSet): Integer; inline;
function FpFD_ISSET(Fd: Integer; const Fds: TFDSet): Integer; inline;
implementation
function FpLStat(const Path: RawByteString; var Info: Stat): Integer;
begin
  Result := FpLStat(Path, @Info)
end;
function FpFD_ZERO(out Fds: TFDSet): Integer;
begin
  FillChar(Fds, SizeOf(Fds), 0);
  Result := 0
end;
function FpFDFillSet(var Fds: TFDSet): Integer;
begin
  FillChar(Fds, SizeOf(Fds), $FF);
  Result := 0
end;
function FpFD_SET(Fd: Integer; var Fds: TFDSet): Integer;
var I: Integer;
begin
  if Cardinal(Fd) >= FD_MAXFDSET then Exit(-1);
  I := Fd div BitsInWord;
  Fds[I] := Fds[I] or (TFDSetEl(1) shl (Fd mod BitsInWord));
  Result := 0
end;
function FpFD_CLR(Fd: Integer; var Fds: TFDSet): Integer;
var I: Integer;
begin
  if Cardinal(Fd) >= FD_MAXFDSET then Exit(-1);
  I := Fd div BitsInWord;
  Fds[I] := Fds[I] and not (TFDSetEl(1) shl (Fd mod BitsInWord));
  Result := 0
end;
function FpFD_ISSET(Fd: Integer; const Fds: TFDSet): Integer;
begin
  if Cardinal(Fd) >= FD_MAXFDSET then Exit(-1);
  Result := (Fds[Fd div BitsInWord] shr (Fd mod BitsInWord)) and 1
end;
function FpS_ISREG(Mode: TMode): Boolean; begin Result := Mode and S_IFMT = S_IFREG end;
function FpS_ISDIR(Mode: TMode): Boolean; begin Result := Mode and S_IFMT = S_IFDIR end;
function FpS_ISLNK(Mode: TMode): Boolean; begin Result := Mode and S_IFMT = S_IFLNK end;
function FpReadLink(const Name: RawByteString): RawByteString;
var N: Integer;
begin
  N := 128;
  repeat
    SetLength(Result, N * 2);
    N := FpReadLink(PAnsiChar(Name), PAnsiChar(Result), Length(Result));
    if N < 0 then Exit('')
  until N < Length(Result);
  SetLength(Result, N)
end;
end.
