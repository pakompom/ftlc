unit CocoaAll;
{$mode objfpc}{$modeswitch objectivec1}
{$linkframework Cocoa}
{$linklib objc}

interface

type
  NSUInteger = PtrUInt;
  NSInteger = PtrInt;
  unichar = Word;

  NSObject = objcclass external
    class function alloc: id; message 'alloc';
    function init: id; message 'init';
    function retain: id; message 'retain';
    procedure release; message 'release';
  end;
  NSString = objcclass external (NSObject)
    class function stringWithUTF8String(S: PAnsiChar): NSString; message 'stringWithUTF8String:';
    function UTF8String: PAnsiChar; message 'UTF8String';
    function length: NSUInteger; message 'length';
    function characterAtIndex(Index: NSUInteger): unichar; message 'characterAtIndex:';
  end;
  NSResponder = objcclass external (NSObject) end;
  NSWindow = objcclass external (NSResponder) end;
  NSArray = objcclass external (NSObject)
    function count: NSUInteger; message 'count';
    function objectAtIndex(Index: NSUInteger): id; message 'objectAtIndex:';
  end;

  NSSearchPathDirectory = NSUInteger;
  NSSearchPathDomainMask = NSUInteger;
const
  NSApplicationDirectory = 1;
  NSLibraryDirectory = 5;
  NSDocumentDirectory = 9;
  NSCachesDirectory = 13;
  NSApplicationSupportDirectory = 14;
  NSDownloadsDirectory = 15;

  NSUserDomainMask = 1;
  NSLocalDomainMask = 2;
  NSNetworkDomainMask = 4;
  NSSystemDomainMask = 8;
  NSAllDomainsMask = $FFFF;

function NSSearchPathForDirectoriesInDomains(Directory: NSSearchPathDirectory;
  Domains: NSSearchPathDomainMask; ExpandTilde: ObjCBOOL): NSArray; cdecl; external;
function NSHomeDirectory: NSString; cdecl; external;
function NSTemporaryDirectory: NSString; cdecl; external;

implementation
end.
