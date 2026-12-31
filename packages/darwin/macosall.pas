unit MacOSAll;
{$mode objfpc}
{$linkframework CoreFoundation}

interface

type
  CFIndex = PtrInt;
  CFStringEncoding = Cardinal;
  CFURLPathStyle = CFIndex;
  CFTypeRef = Pointer;
  CFStringRef = ^LongInt;
  CFURLRef = ^LongInt;
  __CFBundle = record end;
  CFBundleRef = ^__CFBundle;
const
  kCFURLPOSIXPathStyle = 0;
  kCFStringEncodingUTF8 = $08000100;

function CFBundleGetMainBundle: CFBundleRef; cdecl; external;
function CFBundleCopyExecutableURL(Bundle: CFBundleRef): CFURLRef; cdecl; external;
function CFBundleCopyBundleURL(Bundle: CFBundleRef): CFURLRef; cdecl; external;
function CFURLCopyFileSystemPath(URL: CFURLRef; PathStyle: CFURLPathStyle): CFStringRef; cdecl; external;
function CFStringGetLength(S: CFStringRef): CFIndex; cdecl; external;
function CFStringGetSystemEncoding: CFStringEncoding; cdecl; external;
function CFStringGetPascalString(S: CFStringRef; Buffer: Pointer; BufferSize: CFIndex;
  Encoding: CFStringEncoding): Boolean; cdecl; external;
function CFStringGetCString(S: CFStringRef; Buffer: PAnsiChar; BufferSize: CFIndex;
  Encoding: CFStringEncoding): Boolean; cdecl; external;
procedure CFRelease(Value: CFTypeRef); cdecl; external;

implementation
end.
