
namespace RobRunSpooferGui
{
    public partial class App
    {
        const string XamlB = @"       <ScrollViewer x:Name='tableScroll' Grid.Row='1' VerticalScrollBarVisibility='Hidden' HorizontalScrollBarVisibility='Disabled' Padding='0,2,0,6'>
        <ItemsControl x:Name='rowList'>
         <ItemsControl.ItemTemplate>
          <DataTemplate>
           <Grid Margin='10,0'>
            <Grid.ColumnDefinitions>
             <ColumnDefinition Width='1.4*'/>
             <ColumnDefinition Width='2*'/>
             <ColumnDefinition Width='2*'/>
             <ColumnDefinition Width='104'/>
            </Grid.ColumnDefinitions>
            <Border Grid.ColumnSpan='4' Visibility='{Binding SectionVis}' Background='#0F1B29' CornerRadius='8' Padding='10,6' Margin='0,10,0,4'>
             <StackPanel Orientation='Horizontal'>
              <Border Width='3' Height='12' CornerRadius='1.5' Background='#2BE8B7' Margin='0,0,8,0'/>
              <TextBlock Text='{Binding Section}' FontSize='10.5' FontWeight='Bold' Foreground='#2BE8B7'/>
             </StackPanel>
            </Border>
            <Border Grid.ColumnSpan='4' Visibility='{Binding InfoVis}' Padding='10,7'>
             <TextBlock Text='{Binding Info}' FontSize='11.5' Foreground='#7A8DA5' TextWrapping='Wrap'/>
            </Border>
            <Grid Grid.ColumnSpan='4' Visibility='{Binding DataVis}' MinHeight='36'>
             <Grid.ColumnDefinitions>
              <ColumnDefinition Width='1.4*'/>
              <ColumnDefinition Width='2*'/>
              <ColumnDefinition Width='2*'/>
              <ColumnDefinition Width='104'/>
             </Grid.ColumnDefinitions>
             <Border Grid.ColumnSpan='4' BorderBrush='#111C2A' BorderThickness='0,0,0,1'/>
             <TextBlock Text='{Binding Item}' ToolTip='{Binding Item}' FontSize='12' Foreground='#DCE7F4' VerticalAlignment='Center' Margin='8,0,10,0' TextTrimming='CharacterEllipsis'/>
             <TextBlock Grid.Column='1' Text='{Binding Before}' ToolTip='{Binding BeforeFull}' FontSize='11.5' FontFamily='Consolas' Foreground='#8195AD' VerticalAlignment='Center' Margin='8,0,10,0' TextTrimming='CharacterEllipsis'/>
             <TextBlock Grid.Column='2' Text='{Binding After}' ToolTip='{Binding AfterFull}' FontSize='11.5' FontFamily='Consolas' Foreground='{Binding AfterFg}' VerticalAlignment='Center' Margin='8,0,10,0' TextTrimming='CharacterEllipsis'/>
             <Border Grid.Column='3' Background='{Binding StatusBg}' CornerRadius='7' Padding='9,4' HorizontalAlignment='Right' VerticalAlignment='Center'>
              <TextBlock Text='{Binding Status}' FontSize='9.5' FontWeight='Bold' Foreground='{Binding StatusFg}'/>
             </Border>
            </Grid>
           </Grid>
          </DataTemplate>
         </ItemsControl.ItemTemplate>
        </ItemsControl>
       </ScrollViewer>
       <StackPanel x:Name='emptyState' Grid.Row='1' VerticalAlignment='Center' HorizontalAlignment='Center'>
        <Border Width='46' Height='46' CornerRadius='14' Background='#101C2B' HorizontalAlignment='Center'>
         <TextBlock Text='&#x2726;' FontSize='20' Foreground='#2BE8B7' HorizontalAlignment='Center' VerticalAlignment='Center'/>
        </Border>
        <TextBlock Text='Nenhuma execução ainda' FontSize='14' FontWeight='SemiBold' Foreground='#C9D7E8' HorizontalAlignment='Center' Margin='0,12,0,0'/>
        <TextBlock Text='Clique em SPOOF 1-CLICK para rotacionar tudo e comparar antes x depois' FontSize='11.5' Foreground='#6E8199' HorizontalAlignment='Center' Margin='0,4,0,0'/>
       </StackPanel>
      </Grid>
     </Border>
    </Grid>
   </Grid>
   <Grid Grid.Row='2' Margin='26,0,26,0'>
    <Grid.ColumnDefinitions>
     <ColumnDefinition Width='*'/>
     <ColumnDefinition Width='Auto'/>
    </Grid.ColumnDefinitions>
    <TextBlock x:Name='footerPath' Text='Relatório completo: %TEMP%\spoofer_report.txt' FontSize='10' Foreground='#56687E' VerticalAlignment='Center'/>
    <TextBlock Grid.Column='1' Text='Rob Run Spoofer v3.0 · Kernel.sys embutido · sem reboot' FontSize='10' Foreground='#56687E' VerticalAlignment='Center'/>
   </Grid>
  </Grid>
 </Border>
</Window>";
    }
}
