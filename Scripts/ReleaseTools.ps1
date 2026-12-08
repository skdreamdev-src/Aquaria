# Helpers for Package.ps1 and ReleaseCheck.ps1 (M36): the project's identity, the packaged
# executables and their Windows resources (version information and icons). Dot-source it.

# The project's identity as Config\DefaultGame.ini states it: what the executables, the Help panel
# and the log carry.
function Get-AquariaIdentity {
    param([Parameter(Mandatory)][string]$Root)
    $ini = Join-Path $Root 'Config\DefaultGame.ini'
    $identity = [ordered]@{ ProjectName = ''; ProjectVersion = ''; CompanyName = ''; CopyrightNotice = '' }
    $inSection = $false
    foreach ($line in Get-Content -LiteralPath $ini) {
        if ($line -match '^\s*\[(.+)\]\s*$') {
            $inSection = $Matches[1] -eq '/Script/EngineSettings.GeneralProjectSettings'
            continue
        }
        if ($inSection -and $line -match '^\s*([A-Za-z]+)\s*=\s*(.*?)\s*$' -and $identity.Contains($Matches[1])) {
            $identity[$Matches[1]] = $Matches[2]
        }
    }
    [pscustomobject]$identity
}

# What a package's cooked manifest must list (Manifest_UFSFiles_Win64.txt; the cook writes to the
# engine's store, not to loose files): the materials the game loads by path (the setting's, M40,
# among them), and the art (M37):
# the art materials, the plants' motion collection (M38) and every mesh Scripts\Art\Blender
# exported (Art\Export\<kind>\<name>.json), which ImportArt.py imports to
# /Game/Aquaria/Art/<kind>/<name>. Paths as the manifest spells them.
function Get-AquariaCookedAssets {
    param([Parameter(Mandatory)][string]$Root)
    $assets = @(
        'Aquaria/Content/Aquaria/Effects/M_AquariaCaustics.uasset',
        'Aquaria/Content/Aquaria/Effects/M_AquariaGlass.uasset',
        'Aquaria/Content/Aquaria/Effects/M_AquariaSubstrate.uasset',
        'Aquaria/Content/Aquaria/Effects/M_AquariaBackdrop.uasset',
        'Aquaria/Content/Aquaria/Effects/M_AquariaBubble.uasset',
        'Aquaria/Content/Aquaria/Effects/M_AquariaEquipment.uasset',
        'Aquaria/Content/Aquaria/Art/Materials/M_AquariaScape.uasset',
        'Aquaria/Content/Aquaria/Art/Materials/M_AquariaPlant.uasset',
        'Aquaria/Content/Aquaria/Art/Materials/MPC_AquariaMotion.uasset',
        'Aquaria/Content/Aquaria/Art/Materials/M_AquariaFish.uasset'
    )
    $export = Join-Path $Root 'Art\Export'
    if (Test-Path -LiteralPath $export) {
        foreach ($kind in Get-ChildItem -LiteralPath $export -Directory | Sort-Object Name) {
            foreach ($record in Get-ChildItem -LiteralPath $kind.FullName -File -Filter '*.json' | Sort-Object Name) {
                $assets += "Aquaria/Content/Aquaria/Art/$($kind.Name)/$($record.BaseName).uasset"
            }
        }
    }
    $assets
}

# The assets of Get-AquariaCookedAssets that a package's manifest lacks (all of them when it has none).
function Get-MissingCookedAssets {
    param([Parameter(Mandatory)][string]$Root, [Parameter(Mandatory)][string]$Package)
    $expected = @(Get-AquariaCookedAssets -Root $Root)
    $manifest = Join-Path $Package 'Manifest_UFSFiles_Win64.txt'
    if (-not (Test-Path -LiteralPath $manifest)) { return $expected }
    $staged = Get-Content -LiteralPath $manifest
    @($expected | Where-Object { -not ($staged | Select-String -SimpleMatch -Quiet $_) })
}

# The game's own executable inside a package's Windows folder (the starter Aquaria.exe runs it).
function Get-AquariaGameExe {
    param([Parameter(Mandatory)][string]$Package, [Parameter(Mandatory)][string]$Configuration)
    $name = if ($Configuration -eq 'Shipping') { 'Aquaria-Win64-Shipping.exe' } else { 'Aquaria.exe' }
    Join-Path $Package "Aquaria\Binaries\Win64\$name"
}

# The commit a package is built from: its id, and whether the working tree differed from it
# (changed, added or untracked files; ignored ones, such as Saved, do not count).
function Get-AquariaCommit {
    param([Parameter(Mandatory)][string]$Root)
    $git = Get-Command git -ErrorAction SilentlyContinue
    if (-not $git) {
        return [pscustomobject]@{ Commit = ''; Dirty = $true; Error = 'git was not found' }
    }
    $commit = (& git -C $Root rev-parse HEAD 2>$null | Select-Object -First 1)
    # Untracked files count too: a file not yet added (a new icon, say) can be built into a package
    # that its commit would not reproduce.
    $changes = @(& git -C $Root status --porcelain 2>$null)
    [pscustomobject]@{ Commit = "$commit".Trim(); Dirty = ($changes.Count -gt 0); Error = '' }
}

if (-not ('AquariaResources' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.InteropServices;

// Reads and writes an executable's resources with the Win32 resource functions.
public static class AquariaResources
{
    public const int RT_ICON = 3;
    public const int RT_GROUP_ICON = 14;
    public const int RT_VERSION = 16;
    const uint LOAD_LIBRARY_AS_DATAFILE = 0x2;
    const uint LOAD_LIBRARY_AS_IMAGE_RESOURCE = 0x20;

    delegate bool EnumNameProc(IntPtr module, IntPtr type, IntPtr name, IntPtr param);
    delegate bool EnumLangProc(IntPtr module, IntPtr type, IntPtr name, ushort language, IntPtr param);

    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern IntPtr LoadLibraryEx(string file, IntPtr reserved, uint flags);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool FreeLibrary(IntPtr module);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool EnumResourceNames(IntPtr module, IntPtr type, EnumNameProc callback, IntPtr param);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool EnumResourceLanguages(IntPtr module, IntPtr type, IntPtr name, EnumLangProc callback, IntPtr param);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr FindResourceEx(IntPtr module, IntPtr type, IntPtr name, ushort language);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr LoadResource(IntPtr module, IntPtr resource);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr LockResource(IntPtr data);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern uint SizeofResource(IntPtr module, IntPtr resource);
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern IntPtr BeginUpdateResource(string file, bool deleteExisting);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool UpdateResource(IntPtr update, IntPtr type, IntPtr name, ushort language, byte[] data, uint size);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool EndUpdateResource(IntPtr update, bool discard);

    public sealed class Entry
    {
        public long Name;
        public ushort Language;
        public byte[] Data;
    }

    // Every resource of a type with a numeric name, in every language.
    public static List<Entry> Read(string file, int type)
    {
        List<Entry> entries = new List<Entry>();
        IntPtr module = LoadLibraryEx(file, IntPtr.Zero, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        if (module == IntPtr.Zero)
        {
            throw new Win32Exception(Marshal.GetLastWin32Error(), "cannot open " + file);
        }
        try
        {
            List<IntPtr> names = new List<IntPtr>();
            // False with no resources of the type: then there is nothing to read.
            EnumResourceNames(module, (IntPtr)type, (m, t, name, p) => { names.Add(name); return true; }, IntPtr.Zero);
            foreach (IntPtr name in names)
            {
                if (((ulong)name.ToInt64() >> 16) != 0)
                {
                    continue; // a string name: not one the build writes
                }
                List<ushort> languages = new List<ushort>();
                EnumResourceLanguages(module, (IntPtr)type, name, (m, t, n, language, p) => { languages.Add(language); return true; }, IntPtr.Zero);
                foreach (ushort language in languages)
                {
                    IntPtr found = FindResourceEx(module, (IntPtr)type, name, language);
                    IntPtr loaded = found == IntPtr.Zero ? IntPtr.Zero : LoadResource(module, found);
                    IntPtr locked = loaded == IntPtr.Zero ? IntPtr.Zero : LockResource(loaded);
                    if (locked == IntPtr.Zero)
                    {
                        throw new Win32Exception(Marshal.GetLastWin32Error(), "cannot read resource " + name.ToInt64() + " of " + file);
                    }
                    byte[] data = new byte[SizeofResource(module, found)];
                    Marshal.Copy(locked, data, 0, data.Length);
                    entries.Add(new Entry { Name = name.ToInt64(), Language = language, Data = data });
                }
            }
        }
        finally
        {
            FreeLibrary(module);
        }
        return entries;
    }

    // Gives To the version resource of From (its only one), in place of its own.
    public static void CopyVersion(string from, string to)
    {
        List<Entry> source = Read(from, RT_VERSION);
        if (source.Count != 1)
        {
            throw new InvalidOperationException(from + " has " + source.Count + " version resources, not one");
        }
        Entry version = source[0];
        List<Entry> old = Read(to, RT_VERSION);
        IntPtr update = BeginUpdateResource(to, false);
        if (update == IntPtr.Zero)
        {
            throw new Win32Exception(Marshal.GetLastWin32Error(), "cannot update " + to);
        }
        bool written = false;
        try
        {
            foreach (Entry entry in old)
            {
                if (entry.Name != version.Name || entry.Language != version.Language)
                {
                    if (!UpdateResource(update, (IntPtr)RT_VERSION, (IntPtr)entry.Name, entry.Language, null, 0))
                    {
                        throw new Win32Exception(Marshal.GetLastWin32Error(), "cannot remove the version resource of " + to);
                    }
                }
            }
            if (!UpdateResource(update, (IntPtr)RT_VERSION, (IntPtr)version.Name, version.Language, version.Data, (uint)version.Data.Length))
            {
                throw new Win32Exception(Marshal.GetLastWin32Error(), "cannot write the version resource of " + to);
            }
            written = true;
        }
        finally
        {
            if (!EndUpdateResource(update, !written) && written)
            {
                throw new Win32Exception(Marshal.GetLastWin32Error(), "cannot save " + to);
            }
        }
    }
}
'@
}

# The SHA-256 of each image an .ico file holds, as Windows keeps it in an executable's RT_ICON.
function Get-IcoImageHashes {
    param([Parameter(Mandatory)][string]$Path)
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    $count = [BitConverter]::ToUInt16($bytes, 4)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        for ($i = 0; $i -lt $count; $i++) {
            $entry = 6 + 16 * $i
            $size = [BitConverter]::ToUInt32($bytes, $entry + 8)
            $offset = [BitConverter]::ToUInt32($bytes, $entry + 12)
            $width = if ($bytes[$entry] -eq 0) { 256 } else { [int]$bytes[$entry] }
            [pscustomobject]@{ Size = $width; Hash = [BitConverter]::ToString($sha.ComputeHash($bytes, $offset, $size)) }
        }
    }
    finally {
        $sha.Dispose()
    }
}

# The SHA-256 of each icon image an executable holds.
function Get-ExeIconHashes {
    param([Parameter(Mandatory)][string]$Path)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        foreach ($entry in [AquariaResources]::Read($Path, [AquariaResources]::RT_ICON)) {
            [BitConverter]::ToString($sha.ComputeHash($entry.Data))
        }
    }
    finally {
        $sha.Dispose()
    }
}

# What is wrong with an executable's version information and icon, if anything (an empty list).
function Test-AquariaExe {
    param(
        [Parameter(Mandatory)][string]$Path,
        [Parameter(Mandatory)]$Identity,
        [Parameter(Mandatory)][string]$Icon
    )
    $problems = @()
    $name = Split-Path $Path -Leaf
    if (-not (Test-Path -LiteralPath $Path)) {
        return @("no $Path")
    }
    $info = (Get-Item -LiteralPath $Path).VersionInfo
    $expected = [ordered]@{
        ProductName = $Identity.ProjectName; FileDescription = $Identity.ProjectName
        ProductVersion = $Identity.ProjectVersion; FileVersion = $Identity.ProjectVersion
        CompanyName = $Identity.CompanyName; LegalCopyright = $Identity.CopyrightNotice
    }
    foreach ($field in $expected.Keys) {
        # Exactly, case included: "Aquaria" is not the name players are shown.
        if ("$($info.$field)" -cne "$($expected[$field])") {
            $problems += "$name's $field is '$($info.$field)', not '$($expected[$field])'"
        }
    }
    if (-not (Test-Path -LiteralPath $Icon)) {
        return $problems + @("no icon at $Icon to compare $name's with")
    }
    try {
        $held = @(Get-ExeIconHashes -Path $Path)
        $missing = @(Get-IcoImageHashes -Path $Icon | Where-Object { $held -notcontains $_.Hash } | ForEach-Object { $_.Size })
        if ($missing.Count -gt 0) {
            $problems += "$name lacks the icon's $($missing -join ', ') px image(s) (Build\Windows\Application.ico)"
        }
    }
    catch {
        $problems += "$name's icons could not be read: $($_.Exception.Message)"
    }
    $problems
}
