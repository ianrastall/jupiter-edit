; Retire the original Start entry only when it belongs to this installation.
[InstallDelete]
Type: files; Name: "{userprograms}\JupiterEdit.lnk"; Check: IsPreviousShortcut
Type: files; Name: "{app}\jupiteredit-cli.exe"; Check: IsPreviousInstall
Type: files; Name: "{app}\JupiterEdit.exe"; Check: IsPreviousInstall

[Code]
function IsPreviousInstall: Boolean;
begin
  Result := FileExists(ExpandConstant('{app}\JupiterEdit.exe')) and
            FileExists(ExpandConstant('{app}\unins000.dat'));
end;

function IsPreviousShortcut: Boolean;
var
  Shell, Link: Variant;
  Shortcut: String;
begin
  Result := False;
  Shortcut := ExpandConstant('{userprograms}\JupiterEdit.lnk');
  if not IsPreviousInstall or not FileExists(Shortcut) then exit;
  try
    Shell := CreateOleObject('WScript.Shell');
    Link := Shell.CreateShortcut(Shortcut);
    Result := CompareText(Link.TargetPath, ExpandConstant('{app}\JupiterEdit.exe')) = 0;
  except
    Log('Could not check the previous shortcut. Leaving it in place.');
  end;
end;
