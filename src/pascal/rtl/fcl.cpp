// MIT License, see LICENSE
#include "pascal/pascal.h"

namespace Ftl::Pascal {

String fcl_unit(StringView name) {
    if (name == "fgl") return R"pas(
unit FGL;
{$mode objfpc}{$H+}
interface
uses SysUtils;
const MaxListSize = MaxInt div 4;
type
  EListError = class(Exception) end;
  generic TFPGListData<T> = array of T;
  generic TFPGListEnumerator<T> = class
  private
    FItems: ^specialize TFPGListData<T>;
    FCount: PInteger;
    FPosition: Integer;
    function GetCurrent: T;
  public
    constructor Create(var AItems: specialize TFPGListData<T>; var ACount: Integer);
    function MoveNext: Boolean;
    property Current: T read GetCurrent;
  end;
  generic TFPGList<T> = class
  private
    FItems: specialize TFPGListData<T>;
    FCount: Integer;
    function Get(Index: Integer): T;
    procedure Put(Index: Integer; const Item: T);
    function GetCapacity: Integer;
    procedure SetCapacity(Value: Integer);
    procedure SetCount(Value: Integer);
    procedure Grow;
    function GetFirst: T;
    function GetLast: T;
    procedure SetFirst(const Value: T);
    procedure SetLast(const Value: T);
  public
    destructor Destroy; override;
    function Add(const Item: T): Integer;
    procedure Insert(Index: Integer; const Item: T);
    procedure Delete(Index: Integer);
    function IndexOf(const Item: T): Integer;
    function Remove(const Item: T): Integer;
    function Extract(const Item: T): T;
    procedure Clear;
    function GetEnumerator: specialize TFPGListEnumerator<T>;
    property Items[Index: Integer]: T read Get write Put; default;
    property Count: Integer read FCount write SetCount;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property First: T read GetFirst write SetFirst;
    property Last: T read GetLast write SetLast;
  end;
implementation
procedure ListIndexError;
begin raise EListError.Create('List index out of bounds') end;
constructor TFPGListEnumerator.Create(var AItems: specialize TFPGListData<T>; var ACount: Integer);
begin
  inherited Create;
  FItems := @AItems; FCount := @ACount; FPosition := -1
end;
function TFPGListEnumerator.MoveNext: Boolean;
begin Inc(FPosition); Result := FPosition < FCount^ end;
function TFPGListEnumerator.GetCurrent: T;
begin
  if (FPosition < 0) or (FPosition >= FCount^) then ListIndexError;
  Result := FItems^[FPosition]
end;
destructor TFPGList.Destroy;
begin Clear; inherited Destroy end;
function TFPGList.Get(Index: Integer): T;
begin
  if (Index < 0) or (Index >= FCount) then ListIndexError;
  Result := FItems[Index]
end;
procedure TFPGList.Put(Index: Integer; const Item: T);
begin
  if (Index < 0) or (Index >= FCount) then ListIndexError;
  FItems[Index] := Item
end;
function TFPGList.GetCapacity: Integer;
begin Result := Length(FItems) end;
procedure TFPGList.SetCapacity(Value: Integer);
begin
  if (Value < FCount) or (Value > MaxListSize) then raise EListError.Create('Invalid list capacity');
  SetLength(FItems,Value)
end;
procedure TFPGList.SetCount(Value: Integer);
var I: Integer;
begin
  if (Value < 0) or (Value > MaxListSize) then raise EListError.Create('Invalid list count');
  if Value > Length(FItems) then SetCapacity(Value);
  for I := Value to FCount-1 do FItems[I] := Default(T);
  FCount := Value
end;
procedure TFPGList.Grow;
var C, Delta: Integer;
begin
  C := Length(FItems);
  if C > 127 then Delta := C div 4
  else if C > 8 then Delta := 16
  else if C > 3 then Delta := 8
  else Delta := 4;
  if Delta > MaxListSize-C then Delta := MaxListSize-C;
  if Delta = 0 then raise EListError.Create('Invalid list capacity');
  SetCapacity(C+Delta)
end;
function TFPGList.Add(const Item: T): Integer;
begin
  if FCount = Length(FItems) then Grow;
  Result := FCount;
  FItems[FCount] := Item;
  Inc(FCount)
end;
procedure TFPGList.Insert(Index: Integer; const Item: T);
var I: Integer;
begin
  if (Index < 0) or (Index > FCount) then ListIndexError;
  if FCount = Length(FItems) then Grow;
  for I := FCount downto Index+1 do FItems[I] := FItems[I-1];
  FItems[Index] := Item;
  Inc(FCount)
end;
procedure TFPGList.Delete(Index: Integer);
var I, C: Integer;
begin
  if (Index < 0) or (Index >= FCount) then ListIndexError;
  Dec(FCount);
  for I := Index to FCount-1 do FItems[I] := FItems[I+1];
  FItems[FCount] := Default(T);
  C := Length(FItems);
  if (C > 256) and (FCount < C div 4) then SetCapacity(C div 2)
end;
function TFPGList.IndexOf(const Item: T): Integer;
begin
  Result := 0;
  while Result < FCount do begin
    if not (FItems[Result] <> Item) then Exit;
    Inc(Result)
  end;
  Result := -1
end;
function TFPGList.Remove(const Item: T): Integer;
begin Result := IndexOf(Item); if Result >= 0 then Delete(Result) end;
function TFPGList.Extract(const Item: T): T;
var Index: Integer;
begin
  // FGL's Extract searches the stored representation, whereas IndexOf uses
  // the element comparison operator. Transfer ownership with typed assignment.
  Index := 0;
  while Index < FCount do begin
    if CompareMem(@FItems[Index],@Item,SizeOf(T)) then Break;
    Inc(Index)
  end;
  if Index = FCount then Result := Default(T)
  else begin Result := FItems[Index]; Delete(Index) end
end;
procedure TFPGList.Clear;
begin SetCount(0); SetCapacity(0) end;
function TFPGList.GetFirst: T;
begin if FCount = 0 then Result := Default(T) else Result := FItems[0] end;
function TFPGList.GetLast: T;
begin if FCount = 0 then Result := Default(T) else Result := FItems[FCount-1] end;
procedure TFPGList.SetFirst(const Value: T);
begin Put(0,Value) end;
procedure TFPGList.SetLast(const Value: T);
begin Put(FCount-1,Value) end;
function TFPGList.GetEnumerator: specialize TFPGListEnumerator<T>;
begin Result := specialize TFPGListEnumerator<T>.Create(FItems,FCount) end;
end.
)pas";

    if (name == "bufstream") return R"pas(
unit BufStream;
interface
uses Classes, SysUtils;
type
  TWriteBufStream = class(TOwnerStream)
  private
    FData: TBytes;
    FUsed, FSent: Integer;
    FPosition: Int64;
    procedure SetCapacity(Value: Integer);
    function GetCapacity: Integer;
  protected
    function GetSize: Int64; override;
    procedure FlushBuffer; virtual;
  public
    constructor Create(ASource: TStream; ACapacity: Integer = 16384);
    destructor Destroy; override;
    function Read(var Buffer; Count: Integer): Integer; override;
    function Write(const Buffer; Count: Integer): Integer; override;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override; overload;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property BufferSize: Integer read FUsed;
    property BufferPos: Integer read FSent;
  end;
implementation
constructor TWriteBufStream.Create(ASource: TStream; ACapacity: Integer);
begin
  inherited Create(ASource);
  if ASource = nil then raise EStreamError.Create('Missing output stream');
  SetCapacity(ACapacity)
end;
destructor TWriteBufStream.Destroy;
begin try FlushBuffer finally inherited Destroy end end;
procedure TWriteBufStream.SetCapacity(Value: Integer);
begin
  if (Value <= 0) or (Value < FUsed) then raise EStreamError.Create('Buffer too small');
  SetLength(FData,Value)
end;
function TWriteBufStream.GetCapacity: Integer;
begin Result := Length(FData) end;
function TWriteBufStream.GetSize: Int64;
begin Result := FSource.Size end;
procedure TWriteBufStream.FlushBuffer;
var N: Integer;
begin
  while FSent < FUsed do begin
    N := FSource.Write(FData[FSent],FUsed-FSent);
    if N <= 0 then raise EWriteError.Create('Cannot flush output buffer');
    Inc(FSent,N)
  end;
  FUsed := 0;
  FSent := 0
end;
function TWriteBufStream.Read(var Buffer; Count: Integer): Integer;
begin raise EReadError.Create('Cannot read from output buffer') end;
function TWriteBufStream.Write(const Buffer; Count: Integer): Integer;
var N: Integer; Data: PByte;
begin
  Data := @Buffer;
  Result := 0;
  while Result < Count do begin
    if FUsed = Length(FData) then FlushBuffer;
    N := Length(FData)-FUsed;
    if Count-Result < N then N := Count-Result;
    Move(Data[Result],FData[FUsed],N);
    Inc(FUsed,N);
    Inc(FPosition,N);
    Inc(Result,N)
  end
end;
function TWriteBufStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin
  if (Origin <> soCurrent) or (Offset <> 0) then raise EStreamError.Create('Invalid seek');
  Result := FPosition
end;
end.
)pas";

    if (name == "custapp") return R"pas(
unit CustApp;
interface
uses Classes, SysUtils;
type
  TCustomApplication = class(TComponent)
  private
    FTerminated: Boolean;
    function GetExeName: string;
    function FindOption(const Name: string; out Value: string): Boolean;
    function ParseOptions(const ShortOpts: string; const LongOpts: array of string;
                          AllErrors: Boolean; out Args: TStringArray): string;
  protected
    procedure DoRun; virtual; abstract;
    function GetParams(Index: Integer): string; virtual;
    function GetParamCount: Integer; virtual;
  public
    Title: string;
    StopOnException, CaseSensitiveOptions: Boolean;
    OptionChar: Char;
    ExceptionExitCode: Integer;
    constructor Create(AOwner: TComponent); override;
    procedure Initialize; virtual;
    procedure Run;
    procedure Terminate; virtual; overload;
    procedure Terminate(Code: Integer); virtual; overload;
    function HasOption(const Name: string): Boolean; overload;
    function HasOption(const Short: Char; const Long: string): Boolean; overload;
    function GetOptionValue(const Name: string): string; overload;
    function GetOptionValue(const Short: Char; const Long: string): string; overload;
    function CheckOptions(const ShortOpts, LongOpts: string; AllErrors: Boolean = False): string; overload;
    function CheckOptions(const ShortOpts: string; const LongOpts: array of string;
                          AllErrors: Boolean = False): string; overload;
    function GetNonOptions(const ShortOpts: string; const LongOpts: array of string): TStringArray;
    property ExeName: string read GetExeName;
    property Terminated: Boolean read FTerminated;
    property ParamCount: Integer read GetParamCount;
    property Params[Index: Integer]: string read GetParams;
  end;
implementation
constructor TCustomApplication.Create(AOwner: TComponent);
begin
  inherited Create(AOwner);
  OptionChar := '-';
  CaseSensitiveOptions := True
end;
procedure TCustomApplication.Initialize;
begin FTerminated := False end;
procedure TCustomApplication.Run;
begin
  repeat
    try
      DoRun
    except
      on E: Exception do begin
        WriteLn(StdErr,E.ClassName,': ',E.Message);
        if StopOnException then Terminate(ExceptionExitCode)
      end
    end
  until FTerminated
end;
procedure TCustomApplication.Terminate;
begin FTerminated := True end;
procedure TCustomApplication.Terminate(Code: Integer);
begin ExitCode := Code; FTerminated := True end;
function TCustomApplication.GetExeName: string;
begin Result := ExpandFileName(System.ParamStr(0)) end;
function TCustomApplication.GetParams(Index: Integer): string;
begin Result := System.ParamStr(Index) end;
function TCustomApplication.GetParamCount: Integer;
begin Result := System.ParamCount end;

function TCustomApplication.FindOption(const Name: string; out Value: string): Boolean;
var I, P: Integer; Key, S: string; IsLong: Boolean;
begin
  Value := '';
  for I := ParamCount downto 1 do begin
    S := Params[I];
    if (Length(S) < 2) or (S[1] <> OptionChar) then Continue;
    IsLong := S[2] = OptionChar;
    if IsLong then begin
      P := Pos('=',S);
      if P = 0 then P := Length(S)+1;
      Key := Copy(S,3,P-3)
    end else Key := Copy(S,2,Length(S)-1);
    if (Key = Name) or ((not CaseSensitiveOptions) and SameText(Key,Name)) then begin
      if IsLong then Value := Copy(S,P+1,Length(S))
      else if (I < ParamCount) and (Copy(Params[I+1],1,1) <> OptionChar) then Value := Params[I+1];
      Exit(True)
    end
  end;
  Result := False
end;
function TCustomApplication.HasOption(const Name: string): Boolean;
var Value: string;
begin Result := FindOption(Name,Value) end;
function TCustomApplication.HasOption(const Short: Char; const Long: string): Boolean;
begin Result := HasOption(Short) or HasOption(Long) end;
function TCustomApplication.GetOptionValue(const Name: string): string;
begin FindOption(Name,Result) end;
function TCustomApplication.GetOptionValue(const Short: Char; const Long: string): string;
begin if not FindOption(Short,Result) then FindOption(Long,Result) end;

function TCustomApplication.ParseOptions(const ShortOpts: string; const LongOpts: array of string;
                                         AllErrors: Boolean; out Args: TStringArray): string;
var I,J,K,P,N: Integer;
    S,Key,Spec,Shorts,Err: string;
    EndOptions,NeedsValue,HasValue,Optional: Boolean;
begin
  I := 1;
  N := 0;
  EndOptions := False;
  Result := '';
  SetLength(Args,ParamCount);
  Shorts := ShortOpts;
  if not CaseSensitiveOptions then Shorts := LowerCase(Shorts);
  while I <= ParamCount do begin
    S := Params[I];
    Err := '';
    if (S = OptionChar+OptionChar) and not EndOptions then EndOptions := True
    else if EndOptions or (S = '') or (S[1] <> OptionChar) then begin
      Args[N] := S;
      Inc(N)
    end else begin
      Key := S;
      if Length(S) = 1 then Err := 'Invalid'
      else if S[2] = OptionChar then begin
        P := Pos('=',S);
        HasValue := P <> 0;
        if not HasValue then P := Length(S)+1;
        Key := Copy(S,3,P-3);
        Err := 'Invalid';
        for K := 0 to High(LongOpts) do begin
          Spec := LongOpts[K];
          P := Pos(':',Spec);
          NeedsValue := P <> 0;
          Optional := NeedsValue and (P < Length(Spec)) and (Spec[P+1] = ':');
          if NeedsValue then SetLength(Spec,P-1);
          if (Spec = Key) or ((not CaseSensitiveOptions) and SameText(Spec,Key)) then begin
            Err := '';
            if HasValue and not NeedsValue then Err := 'Unexpected';
            if NeedsValue and not HasValue and not Optional then Err := 'Missing';
            Break
          end
        end
      end else begin
        if not CaseSensitiveOptions then S := LowerCase(S);
        for J := 2 to Length(S) do begin
          Key := S[J];
          P := Pos(Key,Shorts);
          if (P = 0) or (Key = ':') then begin Err := 'Invalid'; Break end;
          if (P < Length(Shorts)) and (Shorts[P+1] = ':') then begin
            Optional := (P+1 < Length(Shorts)) and (Shorts[P+2] = ':');
            if (J = Length(S)) and (I < ParamCount) and (Params[I+1] <> '') and
               (Params[I+1][1] <> OptionChar) then Inc(I)
            else if not Optional then Err := 'Missing';
            Break
          end
        end
      end;
      if Err <> '' then begin
        if Result <> '' then Result := Result + LineEnding;
        if Err = 'Missing' then Err := 'Option at position '+IntToStr(I)+' needs an argument : '+Key
        else if Err = 'Unexpected' then Err := 'Option at position '+IntToStr(I)+' does not allow an argument: '+Key
        else Err := 'Invalid option at position '+IntToStr(I)+': "'+Key+'"';
        Result := Result + Err;
        if not AllErrors then Break
      end
    end;
    Inc(I)
  end;
  SetLength(Args,N)
end;
function TCustomApplication.CheckOptions(const ShortOpts: string; const LongOpts: array of string;
                                         AllErrors: Boolean): string;
var Args: TStringArray;
begin Result := ParseOptions(ShortOpts,LongOpts,AllErrors,Args) end;
function TCustomApplication.CheckOptions(const ShortOpts, LongOpts: string; AllErrors: Boolean): string;
var A: TStringArray; I,Start,N: Integer;
begin
  I := 1;
  N := 0;
  while I <= Length(LongOpts) do begin
    if LongOpts[I] <= ' ' then Inc(I)
    else begin
      Start := I;
      while (I <= Length(LongOpts)) and (LongOpts[I] > ' ') do Inc(I);
      SetLength(A,N+1);
      A[N] := Copy(LongOpts,Start,I-Start);
      Inc(N)
    end
  end;
  Result := CheckOptions(ShortOpts,A,AllErrors)
end;
function TCustomApplication.GetNonOptions(const ShortOpts: string; const LongOpts: array of string): TStringArray;
var Errors: string;
begin
  Errors := ParseOptions(ShortOpts,LongOpts,True,Result);
  if Errors <> '' then raise EListError.Create(Errors)
end;
end.
)pas";

    if (name == "eventlog") return R"pas(
unit EventLog;
interface
uses Classes, SysUtils;
type
  TLogType = (ltSystem, ltFile, ltStdOut, ltStdErr);
  TEventLog = class(TComponent)
  private
    FStream: TFileStream;
    FOpened: string;
  protected
    function FormatLogMessage(EventType: TEventType; const Msg: string): string; virtual;
  public
    LogType: TLogType;
    FileName, Identification, TimeStampFormat: string;
    AppendContent, Paused: Boolean;
    EventFilter: TEventTypes;
    DefaultEventType: TEventType;
    constructor Create(AOwner: TComponent); override;
    destructor Destroy; override;
    procedure Log(EventType: TEventType; const Msg: string); overload;
    procedure Log(const Msg: string); overload;
    procedure Info(const Msg: string);
    procedure Warning(const Msg: string);
    procedure Error(const Msg: string);
    procedure Debug(const Msg: string);
  end;
implementation
procedure SystemLog(Priority: Integer; const Line: string); external name 'ps_system_log';
constructor TEventLog.Create(AOwner: TComponent);
begin
  inherited Create(AOwner);
  EventFilter := [etCustom..etDebug];
  Identification := ChangeFileExt(ExtractFileName(ParamStr(0)),'');
  FileName := ChangeFileExt(ParamStr(0),'.log');
  TimeStampFormat := 'yyyy-mm-dd hh:nn:ss.zzz'
end;
destructor TEventLog.Destroy;
begin FStream.Free; inherited Destroy end;
function TEventLog.FormatLogMessage(EventType: TEventType; const Msg: string): string;
const Labels: array[TEventType] of string = ('Custom','Info','Warning','Error','Debug');
begin
  Result := Identification + ' [' + FormatDateTime(TimeStampFormat,Now) +
            ' ' + Labels[EventType] + '] ' + Msg
end;
procedure TEventLog.Log(EventType: TEventType; const Msg: string);
const Priority: array[TEventType] of Integer = (5,6,4,3,7);
var Line: string;
begin
  if Paused or not (EventType in EventFilter) then Exit;
  Line := FormatLogMessage(EventType,Msg);
  case LogType of
    ltStdOut: WriteLn(Line);
    ltStdErr: WriteLn(StdErr,Line);
    ltFile:
      begin
        if FOpened <> FileName then FreeAndNil(FStream);
        if FStream = nil then begin
          if AppendContent and FileExists(FileName) then begin
            FStream := TFileStream.Create(FileName,fmOpenWrite);
            FStream.Position := FStream.Size
          end else FStream := TFileStream.Create(FileName,fmCreate);
          FOpened := FileName
        end;
        Line := Line + LineEnding;
        FStream.WriteBuffer(Line[1],Length(Line))
      end;
    ltSystem: SystemLog(Priority[EventType],Line)
  end
end;
procedure TEventLog.Log(const Msg: string);
begin Log(DefaultEventType,Msg) end;
procedure TEventLog.Info(const Msg: string);
begin Log(etInfo,Msg) end;
procedure TEventLog.Warning(const Msg: string);
begin Log(etWarning,Msg) end;
procedure TEventLog.Error(const Msg: string);
begin Log(etError,Msg) end;
procedure TEventLog.Debug(const Msg: string);
begin Log(etDebug,Msg) end;
end.
)pas";
    return {};
}

} // namespace Ftl::Pascal
