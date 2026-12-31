unit CWString;
interface
implementation
procedure EnableMultibyteInput; external name 'ps_enable_multibyte_input';
initialization
  EnableMultibyteInput
end.
