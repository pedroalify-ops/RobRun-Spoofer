

namespace RobRunSpooferGui
{
    public partial class App
    {
        static string Xaml { get { return XamlA + XamlB; } }

        const string XamlA = @"<Window xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
 xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
 Width='1280' Height='900' WindowStartupLocation='CenterScreen'
 WindowStyle='None' AllowsTransparency='True' Background='Transparent'
 ResizeMode='NoResize' Title='Rob Run Spoofer' FontFamily='Segoe UI'
 TextOptions.TextFormattingMode='Display' UseLayoutRounding='True'>
 <Window.Resources>
  <LinearGradientBrush x:Key='AccentGrad' StartPoint='0,0' EndPoint='1,1'>
   <GradientStop Color='#2BE8B7' Offset='0'/>
   <GradientStop Color='#38BDF8' Offset='1'/>
  </LinearGradientBrush>
  <LinearGradientBrush x:Key='HeroGrad' StartPoint='0,0' EndPoint='1,1'>
   <GradientStop Color='#10251F' Offset='0'/>
   <GradientStop Color='#0C1320' Offset='0.55'/>
   <GradientStop Color='#0A1120' Offset='1'/>
  </LinearGradientBrush>
  <LinearGradientBrush x:Key='ShellGrad' StartPoint='0,0' EndPoint='0,1'>
   <GradientStop Color='#0B121D' Offset='0'/>
   <GradientStop Color='#070A11' Offset='1'/>
  </LinearGradientBrush>
  <Style x:Key='Switch' TargetType='ToggleButton'>
   <Setter Property='Width' Value='42'/>
   <Setter Property='Height' Value='24'/>
   <Setter Property='Cursor' Value='Hand'/>
   <Setter Property='Focusable' Value='False'/>
   <Setter Property='Template'>
    <Setter.Value>
     <ControlTemplate TargetType='ToggleButton'>
      <Border x:Name='track' CornerRadius='12' Background='#1A2636' BorderBrush='#2A3A4E' BorderThickness='1'>
       <Ellipse x:Name='knob' Width='16' Height='16' Fill='#8DA0B8' HorizontalAlignment='Left' Margin='3,0,0,0'/>
      </Border>
      <ControlTemplate.Triggers>
       <Trigger Property='IsChecked' Value='True'>
        <Setter TargetName='track' Property='Background' Value='#123A32'/>
        <Setter TargetName='track' Property='BorderBrush' Value='#2BE8B7'/>
        <Setter TargetName='knob' Property='Fill' Value='#2BE8B7'/>
        <Setter TargetName='knob' Property='HorizontalAlignment' Value='Right'/>
        <Setter TargetName='knob' Property='Margin' Value='0,0,3,0'/>
       </Trigger>
       <Trigger Property='IsEnabled' Value='False'>
        <Setter TargetName='track' Property='Opacity' Value='0.35'/>
       </Trigger>
      </ControlTemplate.Triggers>
     </ControlTemplate>
    </Setter.Value>
   </Setter>
  </Style>
  <Style x:Key='HeroBtn' TargetType='Button'>
   <Setter Property='Cursor' Value='Hand'/>
   <Setter Property='Focusable' Value='False'/>
   <Setter Property='Template'>
    <Setter.Value>
     <ControlTemplate TargetType='Button'>
      <Border x:Name='b' CornerRadius='14' Background='{StaticResource AccentGrad}' Padding='22,15'>
       <ContentPresenter HorizontalAlignment='Center' VerticalAlignment='Center'/>
      </Border>
      <ControlTemplate.Triggers>
       <Trigger Property='IsMouseOver' Value='True'>
        <Setter TargetName='b' Property='Opacity' Value='0.9'/>
       </Trigger>
       <Trigger Property='IsPressed' Value='True'>
        <Setter TargetName='b' Property='Opacity' Value='0.72'/>
       </Trigger>
       <Trigger Property='IsEnabled' Value='False'>
        <Setter TargetName='b' Property='Opacity' Value='0.4'/>
       </Trigger>
      </ControlTemplate.Triggers>
     </ControlTemplate>
    </Setter.Value>
   </Setter>
  </Style>
  <Style x:Key='GhostBtn' TargetType='Button'>
   <Setter Property='Cursor' Value='Hand'/>
   <Setter Property='Focusable' Value='False'/>
   <Setter Property='Foreground' Value='#B9C8DA'/>
   <Setter Property='FontSize' Value='10.5'/>
   <Setter Property='FontWeight' Value='SemiBold'/>
   <Setter Property='Template'>
    <Setter.Value>
     <ControlTemplate TargetType='Button'>
      <Border x:Name='b' CornerRadius='10' Background='#101A28' BorderBrush='#22344A' BorderThickness='1' Padding='14,8'>
       <ContentPresenter HorizontalAlignment='Center' VerticalAlignment='Center'/>
      </Border>
      <ControlTemplate.Triggers>
       <Trigger Property='IsMouseOver' Value='True'>
        <Setter TargetName='b' Property='BorderBrush' Value='#2BE8B7'/>
        <Setter TargetName='b' Property='Background' Value='#122030'/>
       </Trigger>
       <Trigger Property='IsPressed' Value='True'>
        <Setter TargetName='b' Property='Opacity' Value='0.75'/>
       </Trigger>
       <Trigger Property='IsEnabled' Value='False'>
        <Setter TargetName='b' Property='Opacity' Value='0.4'/>
       </Trigger>
      </ControlTemplate.Triggers>
     </ControlTemplate>
    </Setter.Value>
   </Setter>
  </Style>
  <Style x:Key='WinBtn' TargetType='Button'>
   <Setter Property='Width' Value='34'/>
   <Setter Property='Height' Value='30'/>
   <Setter Property='Cursor' Value='Hand'/>
   <Setter Property='Focusable' Value='False'/>
   <Setter Property='Foreground' Value='#8DA0B8'/>
   <Setter Property='FontSize' Value='12'/>
   <Setter Property='Template'>
    <Setter.Value>
     <ControlTemplate TargetType='Button'>
      <Border x:Name='b' CornerRadius='8' Background='Transparent'>
       <ContentPresenter HorizontalAlignment='Center' VerticalAlignment='Center'/>
      </Border>
      <ControlTemplate.Triggers>
       <Trigger Property='IsMouseOver' Value='True'>
        <Setter TargetName='b' Property='Background' Value='#182334'/>
        <Setter Property='Foreground' Value='#EAF2FB'/>
       </Trigger>
      </ControlTemplate.Triggers>
     </ControlTemplate>
    </Setter.Value>
   </Setter>
  </Style>
 </Window.Resources>
 <Border Margin='14' CornerRadius='22' BorderBrush='#1B2636' BorderThickness='1' Background='{StaticResource ShellGrad}'>
  <Border.Effect>
   <DropShadowEffect BlurRadius='34' ShadowDepth='0' Opacity='0.5' Color='#000000'/>
  </Border.Effect>
  <Grid>
   <Grid.RowDefinitions>
    <RowDefinition Height='64'/>
    <RowDefinition Height='*'/>
    <RowDefinition Height='32'/>
   </Grid.RowDefinitions>
   <Grid x:Name='dragTop' Grid.Row='0' Background='Transparent'>
    <Grid.ColumnDefinitions>
     <ColumnDefinition Width='*'/>
     <ColumnDefinition Width='Auto'/>
    </Grid.ColumnDefinitions>
    <StackPanel Orientation='Horizontal' Margin='24,0,0,0' VerticalAlignment='Center'>
     <Border Width='34' Height='34' CornerRadius='10' Background='{StaticResource AccentGrad}'>
      <TextBlock Text='RR' FontSize='13' FontWeight='Black' Foreground='#04140F' HorizontalAlignment='Center' VerticalAlignment='Center'/>
     </Border>
     <StackPanel Margin='12,0,0,0' VerticalAlignment='Center'>
      <StackPanel Orientation='Horizontal'>
       <TextBlock Text='ROB RUN SPOOFER' FontSize='15' FontWeight='Bold' Foreground='#EAF2FB'/>
       <Border Background='#102A26' BorderBrush='#1E5A4D' BorderThickness='1' CornerRadius='6' Padding='7,2' Margin='10,0,0,0'>
        <TextBlock Text='v3.0 · SEM REBOOT' FontSize='9.5' FontWeight='SemiBold' Foreground='#2BE8B7'/>
       </Border>
      </StackPanel>
      <TextBlock Text='kernel-grade hwid rotator · sinmapper + deep clean' FontSize='10.5' Foreground='#6E8199' Margin='0,2,0,0'/>
     </StackPanel>
    </StackPanel>
    <StackPanel Grid.Column='1' Orientation='Horizontal' VerticalAlignment='Center' Margin='0,0,16,0'>
     <Border x:Name='adminPill' CornerRadius='12' Background='#0B231D' BorderBrush='#155447' BorderThickness='1' Padding='11,6' Margin='0,0,10,0'>
      <StackPanel Orientation='Horizontal'>
       <Ellipse x:Name='adminDot' Width='7' Height='7' Fill='#2BE8B7' VerticalAlignment='Center' Margin='0,0,7,0'/>
       <TextBlock x:Name='adminTxt' Text='ADMIN OK' FontSize='10.5' FontWeight='SemiBold' Foreground='#2BE8B7'/>
      </StackPanel>
     </Border>
     <Button x:Name='btnMin' Style='{StaticResource WinBtn}' Content='&#x2013;'/>
     <Button x:Name='btnClose' Style='{StaticResource WinBtn}' Content='&#x2715;' Margin='4,0,0,0'/>
    </StackPanel>
   </Grid>
   <Grid Grid.Row='1'>
    <Grid.ColumnDefinitions>
     <ColumnDefinition Width='326'/>
     <ColumnDefinition Width='*'/>
    </Grid.ColumnDefinitions>
    <Border x:Name='dragSide' Grid.Column='0' Margin='18,14,0,14' CornerRadius='16' Background='#0B121C' BorderBrush='#172334' BorderThickness='1' Padding='14,14,14,12'>
     <StackPanel>
      <TextBlock Text='PIPELINE' FontSize='10' FontWeight='Bold' Foreground='#6E8199' Margin='4,0,0,2'/>
      <TextBlock Text='Escolha o que rodar no 1-Click' FontSize='10.5' Foreground='#56687E' Margin='4,0,0,10'/>
      <Border Background='#0F1724' BorderBrush='#1D2A3C' BorderThickness='1' CornerRadius='12' Padding='12,9' Margin='0,0,0,8'>
       <Grid>
        <Grid.ColumnDefinitions>
         <ColumnDefinition Width='*'/>
         <ColumnDefinition Width='Auto'/>
        </Grid.ColumnDefinitions>
        <StackPanel>
         <TextBlock Text='Kernel Spoof · SinMapper' FontSize='12' FontWeight='SemiBold' Foreground='#E8F0FA'/>
         <TextBlock Text='Kernel.sys via mapper · SMBIOS, volume, disco' FontSize='10' Foreground='#71849C' Margin='0,2,0,0'/>
        </StackPanel>
        <ToggleButton x:Name='tgKernel' Grid.Column='1' Style='{StaticResource Switch}' IsChecked='True' VerticalAlignment='Center'/>
       </Grid>
      </Border>
      <Border Background='#0F1724' BorderBrush='#1D2A3C' BorderThickness='1' CornerRadius='12' Padding='12,9' Margin='0,0,0,8'>
       <Grid>
        <Grid.ColumnDefinitions>
         <ColumnDefinition Width='*'/>
         <ColumnDefinition Width='Auto'/>
        </Grid.ColumnDefinitions>
        <StackPanel>
         <TextBlock Text='User-mode HWID' FontSize='12' FontWeight='SemiBold' Foreground='#E8F0FA'/>
         <TextBlock Text='Registro, GUIDs, NIC, EDID, WMI' FontSize='10' Foreground='#71849C' Margin='0,2,0,0'/>
        </StackPanel>
        <ToggleButton x:Name='tgUser' Grid.Column='1' Style='{StaticResource Switch}' IsChecked='True' VerticalAlignment='Center'/>
       </Grid>
      </Border>
      <Border Background='#0F1724' BorderBrush='#1D2A3C' BorderThickness='1' CornerRadius='12' Padding='12,9' Margin='0,0,0,8'>
       <Grid>
        <Grid.ColumnDefinitions>
         <ColumnDefinition Width='*'/>
         <ColumnDefinition Width='Auto'/>
        </Grid.ColumnDefinitions>
        <StackPanel>
         <TextBlock Text='Deep Clean' FontSize='12' FontWeight='SemiBold' Foreground='#E8F0FA'/>
         <TextBlock Text='Kefir, EAC, Steam, Prefetch, traces' FontSize='10' Foreground='#71849C' Margin='0,2,0,0'/>
        </StackPanel>
        <ToggleButton x:Name='tgClean' Grid.Column='1' Style='{StaticResource Switch}' IsChecked='True' VerticalAlignment='Center'/>
       </Grid>
      </Border>
      <Border Background='#0F1724' BorderBrush='#1D2A3C' BorderThickness='1' CornerRadius='12' Padding='12,9' Margin='0,0,0,8'>
       <Grid>
        <Grid.ColumnDefinitions>
         <ColumnDefinition Width='*'/>
         <ColumnDefinition Width='Auto'/>
        </Grid.ColumnDefinitions>
        <StackPanel>
         <TextBlock Text='Volume Serial' FontSize='12' FontWeight='SemiBold' Foreground='#E8F0FA'/>
         <TextBlock Text='Força rotação extra no volume C:' FontSize='10' Foreground='#71849C' Margin='0,2,0,0'/>
        </StackPanel>
        <ToggleButton x:Name='tgVol' Grid.Column='1' Style='{StaticResource Switch}' VerticalAlignment='Center'/>
       </Grid>
      </Border>
      <Border Background='#0F1724' BorderBrush='#1D2A3C' BorderThickness='1' CornerRadius='12' Padding='12,9' Margin='0,0,0,12'>
       <Grid>
        <Grid.ColumnDefinitions>
         <ColumnDefinition Width='*'/>
         <ColumnDefinition Width='Auto'/>
        </Grid.ColumnDefinitions>
        <StackPanel>
         <TextBlock Text='Remover o jogo' FontSize='12' FontWeight='SemiBold' Foreground='#E8F0FA'/>
         <TextBlock Text='Apaga Rob Run + EAC após limpar' FontSize='10' Foreground='#71849C' Margin='0,2,0,0'/>
        </StackPanel>
        <ToggleButton x:Name='tgRm' Grid.Column='1' Style='{StaticResource Switch}' VerticalAlignment='Center'/>
       </Grid>
      </Border>
      <Border Background='#0E1724' BorderBrush='#1A2A3C' BorderThickness='1' CornerRadius='12' Padding='12,10'>
       <StackPanel>
        <TextBlock Text='AMBIENTE' FontSize='9.5' FontWeight='Bold' Foreground='#6E8199' Margin='0,0,0,4'/>
        <Grid Margin='0,3,0,0'>
         <Grid.ColumnDefinitions><ColumnDefinition Width='Auto'/><ColumnDefinition Width='*'/><ColumnDefinition Width='Auto'/></Grid.ColumnDefinitions>
         <Ellipse x:Name='dotPriv' Width='7' Height='7' Fill='#2BE8B7' VerticalAlignment='Center' Margin='0,0,8,0'/>
         <TextBlock Grid.Column='1' Text='Privilégio' FontSize='11' Foreground='#8DA0B8'/>
         <TextBlock x:Name='txtPriv' Grid.Column='2' Text='—' FontSize='11' FontWeight='SemiBold' Foreground='#2BE8B7'/>
        </Grid>
        <Grid Margin='0,3,0,0'>
         <Grid.ColumnDefinitions><ColumnDefinition Width='Auto'/><ColumnDefinition Width='*'/><ColumnDefinition Width='Auto'/></Grid.ColumnDefinitions>
         <Ellipse x:Name='dotSteam' Width='7' Height='7' Fill='#5C6D82' VerticalAlignment='Center' Margin='0,0,8,0'/>
         <TextBlock Grid.Column='1' Text='Steam' FontSize='11' Foreground='#8DA0B8'/>
         <TextBlock x:Name='txtSteam' Grid.Column='2' Text='—' FontSize='11' FontWeight='SemiBold' Foreground='#5C6D82'/>
        </Grid>
        <Grid Margin='0,3,0,0'>
         <Grid.ColumnDefinitions><ColumnDefinition Width='Auto'/><ColumnDefinition Width='*'/><ColumnDefinition Width='Auto'/></Grid.ColumnDefinitions>
         <Ellipse x:Name='dotGame' Width='7' Height='7' Fill='#5C6D82' VerticalAlignment='Center' Margin='0,0,8,0'/>
         <TextBlock Grid.Column='1' Text='Rob Run' FontSize='11' Foreground='#8DA0B8'/>
         <TextBlock x:Name='txtGame' Grid.Column='2' Text='—' FontSize='11' FontWeight='SemiBold' Foreground='#5C6D82'/>
        </Grid>
        <Grid Margin='0,3,0,0'>
         <Grid.ColumnDefinitions><ColumnDefinition Width='Auto'/><ColumnDefinition Width='*'/><ColumnDefinition Width='Auto'/></Grid.ColumnDefinitions>
         <Ellipse x:Name='dotEac' Width='7' Height='7' Fill='#5C6D82' VerticalAlignment='Center' Margin='0,0,8,0'/>
         <TextBlock Grid.Column='1' Text='EasyAntiCheat' FontSize='11' Foreground='#8DA0B8'/>
         <TextBlock x:Name='txtEac' Grid.Column='2' Text='—' FontSize='11' FontWeight='SemiBold' Foreground='#5C6D82'/>
        </Grid>
        <Border Height='1' Background='#18253A' Margin='0,8,0,6'/>
        <TextBlock Text='MOTORES' FontSize='9.5' FontWeight='Bold' Foreground='#6E8199' Margin='0,0,0,4'/>
        <Grid Margin='0,3,0,0'>
         <Grid.ColumnDefinitions><ColumnDefinition Width='Auto'/><ColumnDefinition Width='*'/><ColumnDefinition Width='Auto'/></Grid.ColumnDefinitions>
         <Ellipse x:Name='dotKern' Width='7' Height='7' Fill='#2BE8B7' VerticalAlignment='Center' Margin='0,0,8,0'/>
         <TextBlock Grid.Column='1' Text='Kernel' FontSize='11' Foreground='#8DA0B8'/>
         <TextBlock x:Name='txtKernSide' Grid.Column='2' Text='Kernel ON' FontSize='11' FontWeight='SemiBold' Foreground='#2BE8B7'/>
        </Grid>
        <Grid Margin='0,3,0,0'>
         <Grid.ColumnDefinitions><ColumnDefinition Width='Auto'/><ColumnDefinition Width='*'/><ColumnDefinition Width='Auto'/></Grid.ColumnDefinitions>
         <Ellipse x:Name='dotClean' Width='7' Height='7' Fill='#2BE8B7' VerticalAlignment='Center' Margin='0,0,8,0'/>
         <TextBlock Grid.Column='1' Text='Cleaner' FontSize='11' Foreground='#8DA0B8'/>
         <TextBlock x:Name='txtCleanSide' Grid.Column='2' Text='Deep Clean ON' FontSize='11' FontWeight='SemiBold' Foreground='#2BE8B7'/>
        </Grid>
       </StackPanel>
      </Border>
     </StackPanel>
    </Border>
    <Grid Grid.Column='1' Margin='16,14,18,14'>
     <Grid.RowDefinitions>
      <RowDefinition Height='Auto'/>
      <RowDefinition Height='Auto'/>
      <RowDefinition Height='Auto'/>
      <RowDefinition Height='*'/>
     </Grid.RowDefinitions>
     <Border Grid.Row='0' CornerRadius='18' Background='{StaticResource HeroGrad}' BorderBrush='#1C3A38' BorderThickness='1' Padding='22,17,22,17'>
      <Grid>
       <Grid.ColumnDefinitions>
        <ColumnDefinition Width='*'/>
        <ColumnDefinition Width='Auto'/>
       </Grid.ColumnDefinitions>
       <StackPanel>
        <Border HorizontalAlignment='Left' Background='#12312B' CornerRadius='6' Padding='8,3'>
         <TextBlock Text='1-CLICK PIPELINE' FontSize='9.5' FontWeight='Bold' Foreground='#2BE8B7'/>
        </Border>
        <TextBlock Text='Spoof total do Rob Run, sem reboot' FontSize='23' FontWeight='Bold' Foreground='#F2F7FD' Margin='0,8,0,0'/>
        <TextBlock Text='SinMapper (Kernel.sys) + HWID user-mode + Deep Clean · tudo em uma execução' FontSize='11.5' Foreground='#8DA0B8' Margin='0,4,0,0'/>
        <Grid Margin='0,14,0,0'>
         <Grid.ColumnDefinitions>
          <ColumnDefinition Width='*'/>
          <ColumnDefinition Width='Auto'/>
         </Grid.ColumnDefinitions>
         <Border x:Name='progTrack' Height='7' CornerRadius='3.5' Background='#152233' VerticalAlignment='Center'>
          <Border x:Name='progSeg' Width='70' Height='7' CornerRadius='3.5' Background='{StaticResource AccentGrad}' HorizontalAlignment='Left'>
           <Border.RenderTransform>
            <TranslateTransform/>
           </Border.RenderTransform>
          </Border>
         </Border>
         <TextBlock x:Name='txtStatus' Grid.Column='1' Text='Pronto' FontSize='12' FontWeight='SemiBold' Foreground='#2BE8B7' Margin='14,0,0,0' VerticalAlignment='Center'/>
        </Grid>
       </StackPanel>
       <StackPanel Grid.Column='1' Margin='22,0,0,0' VerticalAlignment='Center'>
        <Button x:Name='btnRun' Style='{StaticResource HeroBtn}' Height='58' MinWidth='232'>
         <StackPanel Orientation='Horizontal'>
          <Path Data='M 5,3 L 19,12 L 5,21 Z' Fill='#04140F' Width='15' Height='16' Stretch='Fill' VerticalAlignment='Center' Margin='0,0,10,0'/>
          <TextBlock x:Name='runLabel' Text='SPOOF 1-CLICK' FontSize='15' FontWeight='Bold' Foreground='#04140F' VerticalAlignment='Center'/>
         </StackPanel>
        </Button>
        <StackPanel Orientation='Horizontal' Margin='0,10,0,0' HorizontalAlignment='Center'>
         <Button x:Name='btnSelf' Style='{StaticResource GhostBtn}' Content='SELFTEST'/>
         <Button x:Name='btnOpen' Style='{StaticResource GhostBtn}' Content='RELATÓRIO' Margin='8,0,0,0'/>
        </StackPanel>
       </StackPanel>
      </Grid>
     </Border>
     <UniformGrid Grid.Row='1' Columns='4' Margin='0,12,0,0'>
      <Border Background='#0D1522' BorderBrush='#1B293B' BorderThickness='1' CornerRadius='14' Padding='15,11' Margin='0,0,10,0'>
       <StackPanel>
        <TextBlock Text='IDS ALTERADOS' FontSize='9.5' FontWeight='SemiBold' Foreground='#6E8199'/>
        <TextBlock x:Name='statHwid' Text='0' FontSize='25' FontWeight='Bold' Foreground='#2BE8B7' Margin='0,2,0,0'/>
       </StackPanel>
      </Border>
      <Border Background='#0D1522' BorderBrush='#1B293B' BorderThickness='1' CornerRadius='14' Padding='15,11' Margin='0,0,10,0'>
       <StackPanel>
        <TextBlock Text='ARQUIVOS LIMPOS' FontSize='9.5' FontWeight='SemiBold' Foreground='#6E8199'/>
        <TextBlock x:Name='statFiles' Text='0' FontSize='25' FontWeight='Bold' Foreground='#5AA9FF' Margin='0,2,0,0'/>
       </StackPanel>
      </Border>
      <Border Background='#0D1522' BorderBrush='#1B293B' BorderThickness='1' CornerRadius='14' Padding='15,11' Margin='0,0,10,0'>
       <StackPanel>
        <TextBlock Text='KERNEL' FontSize='9.5' FontWeight='SemiBold' Foreground='#6E8199'/>
        <TextBlock x:Name='statKernel' Text='—' FontSize='25' FontWeight='Bold' Foreground='#5C6D82' Margin='0,2,0,0'/>
       </StackPanel>
      </Border>
      <Border Background='#0D1522' BorderBrush='#1B293B' BorderThickness='1' CornerRadius='14' Padding='15,11'>
       <StackPanel>
        <TextBlock Text='TEMPO' FontSize='9.5' FontWeight='SemiBold' Foreground='#6E8199'/>
        <StackPanel Orientation='Horizontal'>
         <TextBlock x:Name='statTime' Text='—' FontSize='25' FontWeight='Bold' Foreground='#F5B93F' Margin='0,2,0,0'/>
         <TextBlock x:Name='statTimeSub' Text='pronto' FontSize='10' Foreground='#56687E' VerticalAlignment='Bottom' Margin='8,0,0,6'/>
        </StackPanel>
       </StackPanel>
      </Border>
     </UniformGrid>
     <TextBlock x:Name='txtSummary' Grid.Row='2' Text='Pronto · Kernel.sys embutido · sem reboot' FontSize='12.5' FontWeight='SemiBold' Foreground='#7D8FA6' Margin='2,11,0,8'/>
     <Border Grid.Row='3' CornerRadius='16' Background='#0A111C' BorderBrush='#1A2839' BorderThickness='1' ClipToBounds='True'>
      <Grid>
       <Grid.RowDefinitions>
        <RowDefinition Height='Auto'/>
        <RowDefinition Height='*'/>
       </Grid.RowDefinitions>
       <Border Grid.Row='0' Background='#0E1725' BorderBrush='#162334' BorderThickness='0,0,0,1' Padding='18,10'>
        <Grid>
         <Grid.ColumnDefinitions>
          <ColumnDefinition Width='1.4*'/>
          <ColumnDefinition Width='2*'/>
          <ColumnDefinition Width='2*'/>
          <ColumnDefinition Width='104'/>
         </Grid.ColumnDefinitions>
         <TextBlock Text='IDENTIFICADOR' FontSize='9.5' FontWeight='Bold' Foreground='#6E8199'/>
         <TextBlock Grid.Column='1' Text='ANTES' FontSize='9.5' FontWeight='Bold' Foreground='#6E8199'/>
         <TextBlock Grid.Column='2' Text='DEPOIS' FontSize='9.5' FontWeight='Bold' Foreground='#6E8199'/>
         <TextBlock Grid.Column='3' Text='STATUS' FontSize='9.5' FontWeight='Bold' Foreground='#6E8199' HorizontalAlignment='Right'/>
        </Grid>
       </Border>
";
    }
}
