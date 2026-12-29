$ErrorActionPreference='Stop'
$root="$PSScriptRoot\..\..\stages\3.3\src"
$main=Get-Content "$root\main.cpp" -Raw
$module=Get-Content "$root\modules\HydronicModule.h" -Raw
$radio=Get-Content "$root\mesh\RadioLibInterface.h" -Raw
if($module.Contains('4500') -or $main.IndexOf('hydronicRadioReady=true') -lt $main.IndexOf('router->addInterface')){throw 'startup'}
$condition=[regex]::Match($radio,'(?s)bool hydronicIdleRx\(\) \{\s*return (.*?);').Groups[1].Value.Replace('isSending()','tx').Replace('txQueue.empty()','empty').Replace('isIRQPending()','irq').Replace('isActivelyReceiving()','rx').Replace('digitalRead(LORA_DIO1)==LOW','low')
$wake=[regex]::Match($module,'(?s)if \(action\) hydronicWakeAction=0;.*?\n            \}').Value.Replace('if (action)','if (action!=0)').Replace('if (hydronicWakeAction)','if (hydronicWakeAction!=0)')
Add-Type -TypeDefinition @"
public class Logic33 {
public static bool Idle(bool isReceiving,bool tx,bool empty,bool irq,bool rx,bool low){return $condition;}
public static int Step(int action, ref int hydronicWakeAction){ $wake return action; }
}
"@
foreach($n in 0..63){
 $r=[Logic33]::Idle(($n -band 1) -ne 0,($n -band 2) -ne 0,($n -band 4) -ne 0,($n -band 8) -ne 0,($n -band 16) -ne 0,($n -band 32) -ne 0)
 if($r -ne ($n -eq 37)){throw "RX $n"}
}
foreach($a in 0..2){foreach($b in 0..2){
 $pending=[int]$b
 $result=[Logic33]::Step($a,[ref]$pending)
 $expected=if($a){$a}else{$b}
 if($result -ne $expected -or [Logic33]::Step(0,[ref]$pending) -ne 0){throw "wake $a $b"}
}}
'PASS translated logic: 64 RX combinations, 9 PRG combinations, ready ordering'
