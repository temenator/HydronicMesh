$ErrorActionPreference='Stop'
$code=Get-Content "$PSScriptRoot/../../stages/2/src/modules/HydronicEco.h" -Raw
$code=$code.Substring($code.IndexOf('inline int'),$code.IndexOf('template')-$code.IndexOf('inline int')).Replace('inline int','public static int').Replace('uint32_t','int').Replace('int(phase==5?20:5)','(phase==5?20:5)').Replace('int(total-elapsed/1000)','(total-elapsed/1000)')
Add-Type -TypeDefinition ("public class EcoTimer {"+$code+"}")
foreach($i in 0..29){
 $phase=if($i -lt 5){4}elseif($i -lt 25){5}else{6}
 $left=if($phase -eq 5){20}else{5}
 $begin=if($phase -eq 4){0}elseif($phase -eq 5){5}else{25}
 if([EcoTimer]::hydronicEcoDigits($phase,$left,($i-$begin)*1000,$false) -ne (30-$i)){throw "timer $i"}
}
if([EcoTimer]::hydronicEcoDigits(9,0,0,$false) -ne -1 -or [EcoTimer]::hydronicEcoDigits(7,0,0,$false) -ne 0 -or [EcoTimer]::hydronicEcoDigits(6,5,5000,$false) -ne -1 -or [EcoTimer]::hydronicEcoDigits(7,0,0,$true) -ne -2){throw "status"}
'PASS 30 timer ticks, ACK, expired unconfirmed STOP, STOPPED, link loss (translated C#)'
