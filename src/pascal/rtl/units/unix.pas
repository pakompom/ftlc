unit Unix;
interface
uses BaseUnix;
type
  timeval = BaseUnix.timeval;
  TTimeVal = timeval;
  PTimeVal = BaseUnix.PTimeVal;
const
  LOCK_SH = 1; LOCK_EX = 2; LOCK_NB = 4; LOCK_UN = 8;
function FpGetTimeOfDay(Time: PTimeVal; Zone: BaseUnix.PTimeZone): Integer; external name 'ps_fp_gettimeofday';
function FpFlock(Fd, Mode: Integer): Integer; external name 'ps_fp_flock';
function GetHostName: string;
implementation
function GetHostName: string;
var Info: TUtsName;
begin
  if FpUname(Info) = 0 then Result := Info.nodename else Result := ''
end;
end.
