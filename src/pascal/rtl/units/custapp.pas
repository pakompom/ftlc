unit CustApp;
interface
uses Classes, SysUtils;
type
  TCustomApplication = class(TComponent)
  private
    FTerminated: Boolean;
    function GetExeName: string;
    procedure SetCaseSensitiveOptions(Value: Boolean);
    function FindOption(const Name: string; out Value: string): Boolean;
    function ParseOptions(const ShortOpts: string; const LongOpts: array of string;
                          AllErrors: Boolean; out Args: TStringArray): string;
  protected
    procedure DoRun; virtual; abstract;
    function GetParams(Index: Integer): string; virtual;
    function GetParamCount: Integer; virtual;
  public
    Title: string;
    StopOnException, CaseSensitiveShortOptions, CaseSensitiveLongOptions: Boolean;
    OptionChar: Char;
    ExceptionExitCode: Integer;
    constructor Create(AOwner: TComponent); override;
    procedure Initialize; virtual;
    procedure Run;
    procedure Terminate; virtual; overload;
    procedure Terminate(Code: Integer); virtual; overload;
    function FindOptionIndex(const Name: string; var LongOpt: Boolean; StartAt: Integer = -1): Integer;
    function HasOption(const Name: string): Boolean; overload;
    function HasOption(const Short: Char; const Long: string): Boolean; overload;
    function GetOptionValue(const Name: string): string; overload;
    function GetOptionValue(const Short: Char; const Long: string): string; overload;
    function CheckOptions(const ShortOpts, LongOpts: string; AllErrors: Boolean = False): string; overload;
    function CheckOptions(const ShortOpts: string; const LongOpts: array of string;
                          AllErrors: Boolean = False): string; overload;
    function GetNonOptions(const ShortOpts: string; const LongOpts: array of string): TStringArray; overload;
    procedure GetNonOptions(const ShortOpts: string; const LongOpts: array of string; NonOptions: TStrings); overload;
    property CaseSensitiveOptions: Boolean read CaseSensitiveLongOptions write SetCaseSensitiveOptions;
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

procedure TCustomApplication.SetCaseSensitiveOptions(Value: Boolean);
begin
  CaseSensitiveShortOptions := Value;
  CaseSensitiveLongOptions := Value
end;
function TCustomApplication.FindOptionIndex(const Name: string; var LongOpt: Boolean; StartAt: Integer): Integer;
var I, P: Integer; Key, S: string; IsLong, MatchCase: Boolean;
begin
  LongOpt := False;
  if StartAt = -1 then StartAt := ParamCount;
  for I := StartAt downto 1 do begin
    S := Params[I];
    if (Length(S) < 2) or (S[1] <> OptionChar) then Continue;
    IsLong := S[2] = OptionChar;
    if IsLong then begin
      P := Pos('=',S);
      if P = 0 then P := Length(S)+1;
      Key := Copy(S,3,P-3);
      MatchCase := CaseSensitiveLongOptions
    end else begin
      Key := Copy(S,2,Length(S)-1);
      MatchCase := CaseSensitiveShortOptions
    end;
    if (Key = Name) or ((not MatchCase) and SameText(Key,Name)) then begin
      LongOpt := IsLong;
      Exit(I)
    end
  end;
  Result := -1
end;
function TCustomApplication.FindOption(const Name: string; out Value: string): Boolean;
var I, P: Integer; IsLong: Boolean; S: string;
begin
  Value := '';
  I := FindOptionIndex(Name,IsLong);
  Result := I > 0;
  if not Result then Exit;
  if IsLong then begin
    S := Params[I];
    P := Pos('=',S);
    if P > 0 then Value := Copy(S,P+1,Length(S))
  end else if (I < ParamCount) and (Copy(Params[I+1],1,1) <> OptionChar) then
    Value := Params[I+1]
end;
function TCustomApplication.HasOption(const Name: string): Boolean;
var IsLong: Boolean;
begin Result := FindOptionIndex(Name,IsLong) > 0 end;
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
  if not CaseSensitiveShortOptions then Shorts := LowerCase(Shorts);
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
          if (Spec = Key) or ((not CaseSensitiveLongOptions) and SameText(Spec,Key)) then begin
            Err := '';
            if HasValue and not NeedsValue then Err := 'Unexpected';
            if NeedsValue and not HasValue and not Optional then Err := 'Missing';
            Break
          end
        end
      end else begin
        if not CaseSensitiveShortOptions then S := LowerCase(S);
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
procedure TCustomApplication.GetNonOptions(const ShortOpts: string; const LongOpts: array of string;
                                           NonOptions: TStrings);
var Args: TStringArray; Errors: string; I: Integer;
begin
  Errors := ParseOptions(ShortOpts,LongOpts,True,Args);
  if NonOptions <> nil then
    for I := 0 to High(Args) do NonOptions.Add(Args[I]);
  if Errors <> '' then raise EListError.Create(Errors)
end;
end.
