# installer.ps1 : installer Smultron, Camino, Fugu et Cyberduck sur un PC Windows 11.
#
#   Double-clic sur Installer.cmd, dans le dossier du paquet. Ou, dans PowerShell :
#   .\installer.ps1 -Verifier      regarde si le PC convient, et ne change rien
#   .\installer.ps1                installe, ou reprend une installation interrompue
#   .\installer.ps1 -Logiciels camino     un seul : smultron, camino, fugu, cyberduck
#
# Il installe WSL et Debian s'ils manquent, les programmes de Debian nécessaires, puis
# le paquet logiciels-mac.tar.*, fait par paquet.sh sur le PC où tout marche déjà. On
# peut le relancer : il ne refait que ce qui manque. Il ne redémarre jamais le PC et ne
# remplace pas un dossier de logiciel déjà installé, sauf avec -Remplacer, qui garde
# l'ancien. Le paquet contient des fichiers de Mac OS X : ne le publiez pas.
param(
	[switch]$Verifier,
	[switch]$Remplacer,
	[string]$Logiciels = 'tous',
	[string]$Paquet,
	[string]$Dossier = (Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Logiciels Mac'),
	[string]$Distribution = 'Debian'
)
$env:WSL_UTF8 = '1' # sinon wsl.exe écrit en UTF-16
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$ici = Split-Path -Parent $MyInvocation.MyCommand.Path

function Dire($texte) { Write-Host "  $texte" }
function Titre($texte) { Write-Host ''; Write-Host $texte -ForegroundColor Cyan }
function Arreter($texte) { Write-Host ''; Write-Host "ARRÊT : $texte" -ForegroundColor Yellow; exit 1 }
# une commande dans Debian, en root, sans guillemets doubles ; le code de sortie est dans $LASTEXITCODE
function Debian([string]$commande) { wsl.exe -d $Distribution -u root --cd / --exec bash -c $commande }

Titre '1. Le PC'
$build = [Environment]::OSVersion.Version.Build
Dire "Windows, build $build"
if ($build -lt 22000) { Arreter "il faut Windows 11 : sous Windows 10, WSL ne permet pas de machine virtuelle rapide." }
$pc = Get-CimInstance Win32_ComputerSystem
$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
$memoire = [math]::Round($pc.TotalPhysicalMemory / 1GB)
Dire "$($cpu.Name.Trim()), $memoire Go de mémoire"
if ($memoire -lt 14) { Dire "Attention : moins de 16 Go de mémoire. WSL n'en prend que la moitié, et les logiciels peuvent manquer de place." }
# quand un hyperviseur tourne déjà, Windows ne dit plus si la virtualisation est permise
if (-not $pc.HypervisorPresent -and -not $cpu.VirtualizationFirmwareEnabled) {
	Arreter "la virtualisation est coupée dans le BIOS. Activez « Intel VT-x » ou « AMD SVM », puis relancez."
}
Dire 'Virtualisation : oui'
$libre = [math]::Round((Get-PSDrive $env:SystemDrive[0]).Free / 1GB)
Dire "Place libre sur $env:SystemDrive : $libre Go"
$besoin = if ($Logiciels -eq 'tous') { 25 } else { 12 }
if ($libre -lt $besoin) { Arreter "il faut $besoin Go libres sur $env:SystemDrive." }

Titre '2. Le paquet'
if (-not $Paquet) {
	$Paquet = Get-ChildItem $ici -Filter 'logiciels-mac.tar.*' | Where-Object Extension -ne '.sha256' | Select-Object -First 1 -ExpandProperty FullName
}
if ($Paquet -and (Test-Path $Paquet)) {
	$Paquet = (Resolve-Path $Paquet).Path
	Dire $Paquet
	if (Test-Path "$Paquet.sha256") {
		$attendu = ((Get-Content "$Paquet.sha256" -TotalCount 1) -split '\s+')[0]
		if ((Get-FileHash $Paquet -Algorithm SHA256).Hash -ne $attendu) { Arreter 'le paquet est abîmé : copiez-le de nouveau.' }
		Dire 'Empreinte : juste'
	} else { Arreter "le fichier $Paquet.sha256 manque : copiez-le aussi." }
} elseif ($Verifier) { Dire 'Pas encore là' }
else { Arreter "logiciels-mac.tar.* n'est pas à côté de ce script." }

Titre '3. WSL et Debian'
wsl.exe --version *> $null
$wsl = $LASTEXITCODE -eq 0
$distributions = @()
if ($wsl) { $distributions = @(wsl.exe --list --quiet 2>$null | ForEach-Object { $_.Trim() } | Where-Object { $_ }) }
Dire "WSL : $(if ($wsl) { 'oui' } else { 'non' })"
Dire "$Distribution : $(if ($distributions -contains $Distribution) { 'oui' } else { 'non' })"
if ($Verifier) { Titre 'Rien n''a été changé.'; exit 0 }

if (-not $wsl) {
	Dire 'Installation de WSL : Windows demande votre accord.'
	wsl.exe --install --no-distribution
	if ($LASTEXITCODE -ne 0) {
		# le wsl.exe fourni avec Windows refuse parfois : le même WSL, de Microsoft, par winget
		Dire 'Deuxième essai, par winget : Windows demande votre accord.'
		$code = 1
		try { $code = (Start-Process winget.exe -Verb RunAs -Wait -PassThru -ArgumentList 'install --id Microsoft.WSL --exact --source winget --disable-interactivity').ExitCode }
		catch { Dire $_.Exception.Message } # accord refusé, ou pas donné à temps
		if ($code -ne 0) { Dire "winget : code $code"; Arreter "WSL n'a pas pu être installé." }
	}
	wsl.exe --version *> $null
	if ($LASTEXITCODE -ne 0) { Arreter 'redémarrez le PC, puis relancez Installer.cmd : il reprendra ici.' }
}
if ($distributions -notcontains $Distribution) {
	Dire "Téléchargement de $Distribution"
	wsl.exe --install --distribution $Distribution --no-launch
	if ($LASTEXITCODE -ne 0) { Arreter "$Distribution n'a pas pu être installée. Si Windows demande un redémarrage, faites-le, puis relancez." }
}
Debian 'true'
if ($LASTEXITCODE -ne 0) { Arreter "$Distribution ne démarre pas. Redémarrez le PC, puis relancez Installer.cmd." }
Debian 'test -e /dev/kvm'
if ($LASTEXITCODE -ne 0) { Arreter "/dev/kvm manque dans $Distribution. Dans %UserProfile%\.wslconfig, nestedVirtualization ne doit pas être à false." }
Dire 'Machine virtuelle rapide (KVM) : oui'

Titre '4. Les programmes de Debian'
Debian 'export DEBIAN_FRONTEND=noninteractive; apt-get -q update && apt-get -qy install --no-install-recommends qemu-system-x86 qemu-system-gui qemu-system-modules-opengl zstd python3'
if ($LASTEXITCODE -ne 0) { Arreter "les programmes n'ont pas pu être installés. Vérifiez la connexion à Internet, puis relancez." }

Titre '5. Les logiciels'
# un chemin de Windows, vu de Debian
function Chemin($windows) { (wsl.exe -d $Distribution -u root --cd / --exec wslpath -a ($windows -replace '\\', '/')).Trim() }
New-Item -ItemType Directory -Force $Dossier | Out-Null
$options = @()
if ($Remplacer) { $options += 'remplacer' }
wsl.exe -d $Distribution -u root --cd / --exec bash (Chemin (Join-Path $ici 'deballer.sh')) (Chemin $Paquet) (Chemin $Dossier) $Logiciels @options
if ($LASTEXITCODE -ne 0) { Arreter "les logiciels n'ont pas pu être installés." }
$raccourci = (New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path $Dossier 'Mes fichiers Mac.lnk'))
$raccourci.TargetPath = "\\wsl.localhost\$Distribution\root\mach-o\fichiers"
$raccourci.Save()

Titre 'C''est fini.'
Dire "Les lanceurs sont dans $Dossier"
Dire 'Pour écouter le son : ouvrez Camino.cmd, puis lisez le son de la page d''essai.'
