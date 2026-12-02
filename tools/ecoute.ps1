# Mots reconnus dans un fichier .wav (16 kHz, mono), avec leur debut et leur fin en secondes.
param($wav)
Add-Type -AssemblyName System.Speech
$r = New-Object System.Speech.Recognition.SpeechRecognitionEngine (New-Object System.Globalization.CultureInfo 'fr-FR')
$r.LoadGrammar((New-Object System.Speech.Recognition.DictationGrammar))
$r.SetInputToWaveFile($wav)
$shift = 0.0
$last = -1.0
for ($k = 0; $k -lt 400; $k++) {
  try { $res = $r.Recognize() } catch { break }
  if ($res -eq $null) { break }
  # Les positions repartent parfois de zero : on les remet bout a bout.
  $start = $res.Audio.AudioPosition.TotalSeconds
  if ($start + $shift -lt $last - 0.05) { $shift = $last - $start }
  for ($i = 0; $i -lt $res.Words.Count; $i++) {
    $a = $res.GetAudioForWordRange($res.Words[$i], $res.Words[$i])
    $s = $a.AudioPosition.TotalSeconds + $shift
    $e = $s + $a.Duration.TotalSeconds
    "{0:F3}`t{1:F3}`t{2}" -f $s, $e, $res.Words[$i].Text
  }
  $last = $res.Audio.AudioPosition.TotalSeconds + $shift + $res.Audio.Duration.TotalSeconds
}
$r.Dispose()
