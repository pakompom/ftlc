unit Unix;
interface
const
  LOCK_SH = 1; LOCK_EX = 2; LOCK_NB = 4; LOCK_UN = 8;
function FpFlock(Fd, Mode: Integer): Integer; external name 'ps_fp_flock';
implementation
end.
