unit UnixType;
interface
type
  size_t = PtrUInt; psize_t = ^size_t;
  ssize_t = PtrInt; pssize_t = ^ssize_t;
  off_t = Int64; time_t = Int64;
  pid_t = LongInt; uid_t = Cardinal; gid_t = Cardinal;
  {$IFDEF DARWIN}
  mode_t = Word;
  suseconds_t = LongInt;
  {$ELSE}
  mode_t = Cardinal;
  suseconds_t = PtrInt;
  {$ENDIF}
  timeval = record
    tv_sec: time_t;
    tv_usec: suseconds_t;
  end;
  TTimeVal = timeval;
  PTimeVal = ^timeval;
implementation
end.
