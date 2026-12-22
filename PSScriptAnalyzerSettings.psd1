# Used by scripts/check.ps1 (lint) and scripts/format.ps1 (layout).
@{
  # The scripts are run by hand, and Write-Host is how they talk to the person running them.
  ExcludeRules = @('PSAvoidUsingWriteHost')
  Rules        = @{
    PSPlaceOpenBrace           = @{ Enable = $true; OnSameLine = $true; NewLineAfter = $true; IgnoreOneLineBlock = $true }
    PSPlaceCloseBrace          = @{ Enable = $true; NewLineAfter = $false; IgnoreOneLineBlock = $true; NoEmptyLineBefore = $false }
    PSUseConsistentIndentation = @{
      Enable              = $true
      Kind                = 'space'
      IndentationSize     = 2
      PipelineIndentation = 'IncreaseIndentationForFirstPipeline'
    }
    PSUseConsistentWhitespace  = @{ Enable = $true; IgnoreAssignmentOperatorInsideHashTable = $true }
    PSUseCorrectCasing         = @{ Enable = $true }
  }
}
