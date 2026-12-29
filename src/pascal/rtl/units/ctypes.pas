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
