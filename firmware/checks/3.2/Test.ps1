$ErrorActionPreference="Stop"
$code=Get-Content "$PSScriptRoot/../../stages/3.2/src/modules/HydronicCore.h" -Raw
$code=$code -replace '(?m)^#.*$','' -replace 'uint32_t','uint' -replace 'UINT32_MAX','uint.MaxValue' -replace '(?m)^struct (\w+) \{','public class $1 {' -replace '(?m)^    (uint|int|bool|void) ','    public $1 ' -replace '(?m)^};','}' -replace '\) const \{',') {' -replace '&& peer &&','&& peer!=0 &&' -replace '&& id &&','&& id!=0 &&' -replace 'return id &&','return id!=0 &&' -replace '!id \|\|','id==0 ||' -replace '!left \|\|','left==0 ||' -replace '\|\| left\)','|| left!=0)' -replace '\?int\(\(seconds-age\+59\)/60\)','?(int)((seconds-age+59)/60)'
Add-Type -TypeDefinition $code
function Check-HydroState([bool]$ok,[string]$name) { if (!$ok){throw $name};"PASS $name" }
$c=[hydronic.Cycle]::new()
$v=[hydronic.View]::new()
Check-HydroState ($c.phase -eq 7 -and !$c.authorized(99,2,3,3,$true) -and !$c.authorized(2,2,3,3,$false)) 'idle/unknown node/wrong channel'
$v.begin(1,0,1)
Check-HydroState ($v.display(7999) -eq -5 -and $v.display(8000) -eq -2 -and !$v.receive(1,9,0,8000)) 'START / XXX 8s / generic ACK ignored'
Check-HydroState ($c.apply(1,1,0) -and $c.left(0) -eq 1800) 'START'
$v.begin(2,60000,1)
Check-HydroState ($c.apply(1,2,60000) -and $c.left(60000) -eq 1740 -and !$v.receive(1,5,1800,60000) -and $v.receive(2,5,1740,60000) -and $v.display(60000) -eq 29) 'manual retry preserves deadline and rejects stale response'
for($i=60;$i -lt 1800;$i++){ $c.tick($i*1000); if($v.display($i*1000) -ne [math]::Ceiling((1800-$i)/60) -or $c.left($i*1000) -ne 1800-$i){throw "time $i"} }
$c.tick(1800000)
Check-HydroState ($c.phase -eq 7 -and $v.display(1800000) -eq -1 -and $v.receive(2,7,0,1800000) -and $v.display(1800000) -eq -6) 'autonomous expiry and confirmed OFF'
Check-HydroState ($c.apply(1,2,1810000) -and $c.phase -eq 7 -and !$c.apply(1,1,1810000)) 'duplicate and replay'
$v.begin(4,1830000,2)
Check-HydroState ($c.apply(1,3,1820000) -and $c.apply(2,4,1830000) -and $c.phase -eq 7 -and $v.display(1830000) -eq -4 -and !$v.receive(4,5,10,1830000) -and $v.receive(4,7,0,1830001)) 'immediate STOP / SEND_OFF'
$c.apply(1,5,4294967000)|Out-Null
Check-HydroState ($c.left(704) -eq 1799) 'millis rollover'
$v.begin(8,100,1)
Check-HydroState ($v.display(100) -eq -3 -and $v.display(600) -eq -5 -and $v.display(1100) -eq -3 -and $v.receive(8,5,1800,1700) -and $v.display(1700) -eq 30) 'blink START to RUNNING during blank'
Check-HydroState ($v.display(1809700) -eq -2) 'lost STOPPED never displays OFF'
Check-HydroState ($v.receive(8,7,0,1810000)) 'confirmed stop'
foreach($i in 0..6){ $expected=if($i -lt 6 -and $i%2 -eq 0){-6}else{-5}; Check-HydroState ($v.display(1810000+$i*500) -eq $expected) "OFF blink step $i" }
$v.begin(9,1813050,1)
Check-HydroState ($v.display(1813050) -eq -3) 'new START after blank'
