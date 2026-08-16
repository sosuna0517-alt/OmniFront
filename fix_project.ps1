$vcxprojPath = "OmniFront.vcxproj"
$deviceResourcesPath = "Common\DeviceResources.cpp"

# 1. Update VcxProj to disable precompiled headers for ImGui files
if (Test-Path $vcxprojPath) {
    [xml]$xml = Get-Content $vcxprojPath
    $ns = New-Object System.Xml.XmlNamespaceManager($xml.NameTable)
    $ns.AddNamespace("ns", "http://schemas.microsoft.com/developer/msbuild/2003")

    $imguiFiles = @("imgui.cpp", "imgui_draw.cpp", "imgui_tables.cpp", "imgui_widgets.cpp", "imgui_impl_dx12.cpp")
    
    foreach ($file in $imguiFiles) {
        $node = $xml.SelectNodes("//ns:ClCompile[@Include='*\\$file']", $ns)
        foreach ($item in $node) {
            $pch = $item.SelectSingleNode("ns:PrecompiledHeader", $ns)
            if ($null -eq $pch) {
                $pch = $xml.CreateElement("PrecompiledHeader", "http://schemas.microsoft.com/developer/msbuild/2003")
                $pch.InnerText = "NotUsing"
                $item.AppendChild($pch)
            } else {
                $pch.InnerText = "NotUsing"
            }
        }
    }
    $xml.Save($vcxprojPath)
    Write-Host "Successfully updated VcxProj precompiled header settings for ImGui files." -ForegroundColor Green
}

# 2. Fix winrt::get_abi and swapChain assignment in DeviceResources.cpp
if (Test-Path $deviceResourcesPath) {
    $content = Get-Content $deviceResourcesPath -Raw

    # Replace raw m_window with winrt::get_abi(m_window)
    $content = $content -replace 'm_window,\s*&swapChainDesc', 'winrt::get_abi(m_window), &swapChainDesc'

    # Remove incorrect check_hresult wrap around as() assignment
    $content = $content -replace 'winrt::check_hresult\(swapChain1\.as\(m_swapChain\)\);', 'swapChain1.as(m_swapChain);'

    Set-Content -Path $deviceResourcesPath -Value $content
    Write-Host "Successfully updated DeviceResources.cpp COM conversions." -ForegroundColor Green
}
