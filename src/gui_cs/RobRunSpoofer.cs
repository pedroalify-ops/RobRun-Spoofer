




using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Shapes;
using System.Windows.Threading;
using Microsoft.Win32;
using Path = System.IO.Path;

namespace RobRunSpooferGui
{
    public class RowVm
    {
        public string Item { get; set; }
        public string Before { get; set; }
        public string After { get; set; }
        public string Status { get; set; }
        public string BeforeFull { get; set; }
        public string AfterFull { get; set; }
        public string Section { get; set; }
        public string Info { get; set; }
        public Visibility SectionVis { get; set; }
        public Visibility InfoVis { get; set; }
        public Visibility DataVis { get; set; }
        public Brush StatusBg { get; set; }
        public Brush StatusFg { get; set; }
        public Brush AfterFg { get; set; }
    }

    public partial class App : Application
    {
        static readonly Brush BAccent = Frozen(43, 232, 183);
        static readonly Brush BBlue = Frozen(90, 169, 255);
        static readonly Brush BAmber = Frozen(245, 185, 63);
        static readonly Brush BRed = Frozen(242, 107, 111);
        static readonly Brush BText = Frozen(232, 240, 250);
        static readonly Brush BMuted = Frozen(125, 143, 166);
        static readonly Brush BDim = Frozen(95, 112, 132);
        static readonly Brush BOkBg = Frozen(13, 46, 39);
        static readonly Brush BBlueBg = Frozen(16, 36, 61);
        static readonly Brush BWarnBg = Frozen(51, 40, 18);
        static readonly Brush BErrBg = Frozen(60, 24, 27);
        static readonly Brush BNeuBg = Frozen(26, 34, 48);

        static Brush Frozen(byte r, byte g, byte b)
        {
            var br = new SolidColorBrush(Color.FromRgb(r, g, b));
            br.Freeze();
            return br;
        }

        Window win;
        ToggleButton tgKernel, tgUser, tgClean, tgVol, tgRm;
        Button btnRun, btnSelf, btnOpen, btnMin, btnClose;
        TextBlock statHwid, statFiles, statKernel, statTime, statTimeSub, txtStatus, runLabel;
        TextBlock txtPriv, txtSteam, txtGame, txtEac, txtKernSide, txtCleanSide, txtSummary, footerPath, adminTxt;
        Ellipse dotPriv, dotSteam, dotGame, dotEac, dotKern, dotClean, adminDot;
        Border adminPill, progTrack, progSeg;
        ScrollViewer tableScroll;
        ItemsControl rowList;
        StackPanel emptyState;
        TranslateTransform progXf;

        readonly ObservableCollection<RowVm> rows = new ObservableCollection<RowVm>();
        readonly List<string[]> pairs = new List<string[]>();
        readonly List<string> legacyLines = new List<string>();
        readonly DispatcherTimer tick = new DispatcherTimer();

        bool elevated, steamFound, gameFound, eacFound, running, done, ranSelftest;
        int rc, changes, cleaned, phase, verified, monitored;
        DateTime t0;
        string reportPath, coreExe, shotPath;
        bool optAuto, optDemo, optSelf;
        bool argMap = true, argUser = true, argClean = true, argVol = false, argRm = false;
        bool hasOptArgs;

        static readonly string[] GroupOrder = { "SISTEMA", "SMBIOS / WMI", "DISCOS E VOLUMES", "REDE", "EDID / GPU" };

        [STAThread]
        public static void Main()
        {
            var app = new App();
            app.Run();
        }

        protected override void OnStartup(StartupEventArgs e)
        {
            base.OnStartup(e);
            try
            {
                win = (Window)XamlReader.Parse(Xaml);
            }
            catch (Exception ex)
            {
                try { File.WriteAllText(Path.Combine(Path.GetTempPath(), "rr_gui_parse_error.txt"), ex.ToString()); } catch { }
                Shutdown(1);
                return;
            }
            MainWindow = win;
            Bind();
            ParseArgs();
            win.Loaded += Win_Loaded;
            win.Show();
        }

        T F<T>(string name) where T : class
        {
            var o = win.FindName(name) as T;
            if (o == null) throw new Exception("XAML element not found: " + name);
            return o;
        }

        void Bind()
        {
            tgKernel = F<ToggleButton>("tgKernel");
            tgUser = F<ToggleButton>("tgUser");
            tgClean = F<ToggleButton>("tgClean");
            tgVol = F<ToggleButton>("tgVol");
            tgRm = F<ToggleButton>("tgRm");
            btnRun = F<Button>("btnRun");
            btnSelf = F<Button>("btnSelf");
            btnOpen = F<Button>("btnOpen");
            btnMin = F<Button>("btnMin");
            btnClose = F<Button>("btnClose");
            statHwid = F<TextBlock>("statHwid");
            statFiles = F<TextBlock>("statFiles");
            statKernel = F<TextBlock>("statKernel");
            statTime = F<TextBlock>("statTime");
            statTimeSub = F<TextBlock>("statTimeSub");
            txtStatus = F<TextBlock>("txtStatus");
            runLabel = F<TextBlock>("runLabel");
            txtPriv = F<TextBlock>("txtPriv");
            txtSteam = F<TextBlock>("txtSteam");
            txtGame = F<TextBlock>("txtGame");
            txtEac = F<TextBlock>("txtEac");
            txtKernSide = F<TextBlock>("txtKernSide");
            txtCleanSide = F<TextBlock>("txtCleanSide");
            txtSummary = F<TextBlock>("txtSummary");
            footerPath = F<TextBlock>("footerPath");
            adminTxt = F<TextBlock>("adminTxt");
            dotPriv = F<Ellipse>("dotPriv");
            dotSteam = F<Ellipse>("dotSteam");
            dotGame = F<Ellipse>("dotGame");
            dotEac = F<Ellipse>("dotEac");
            dotKern = F<Ellipse>("dotKern");
            dotClean = F<Ellipse>("dotClean");
            adminDot = F<Ellipse>("adminDot");
            adminPill = F<Border>("adminPill");
            progTrack = F<Border>("progTrack");
            progSeg = F<Border>("progSeg");
            tableScroll = F<ScrollViewer>("tableScroll");
            rowList = F<ItemsControl>("rowList");
            emptyState = F<StackPanel>("emptyState");
            progXf = (TranslateTransform)progSeg.RenderTransform;

            rowList.ItemsSource = rows;

            btnRun.Click += (s, ev) => StartRun(false);
            btnSelf.Click += (s, ev) => StartRun(true);
            btnOpen.Click += Open_Click;
            btnMin.Click += (s, ev) => win.WindowState = WindowState.Minimized;
            btnClose.Click += (s, ev) => win.Close();
            tgKernel.Checked += Opt_Changed; tgKernel.Unchecked += Opt_Changed;
            tgUser.Checked += Opt_Changed; tgUser.Unchecked += Opt_Changed;
            tgClean.Checked += Opt_Changed; tgClean.Unchecked += Opt_Changed;
            tgVol.Checked += Opt_Changed; tgVol.Unchecked += Opt_Changed;
            tgRm.Checked += Opt_Changed; tgRm.Unchecked += Opt_Changed;

            var dragTop = win.FindName("dragTop") as FrameworkElement;
            var dragSide = win.FindName("dragSide") as FrameworkElement;
            if (dragTop != null) dragTop.MouseLeftButtonDown += TitleBar_Drag;
            if (dragSide != null) dragSide.MouseLeftButtonDown += TitleBar_Drag;

            tick.Interval = TimeSpan.FromMilliseconds(33);
            tick.Tick += Tick_Tick;
        }

        void ParseArgs()
        {
            string[] a = Environment.GetCommandLineArgs();
            for (int i = 1; i < a.Length; i++)
            {
                switch (a[i])
                {
                    case "--demo": optDemo = true; break;
                    case "--autorun": optAuto = true; break;
                    case "--selftest": optSelf = true; optAuto = true; break;
                    case "--shot": if (i + 1 < a.Length) shotPath = a[++i]; break;
                    case "--opt-map": argMap = true; hasOptArgs = true; break;
                    case "--opt-nomap": argMap = false; hasOptArgs = true; break;
                    case "--opt-user": argUser = true; hasOptArgs = true; break;
                    case "--opt-nouser": argUser = false; hasOptArgs = true; break;
                    case "--opt-clean": argClean = true; hasOptArgs = true; break;
                    case "--opt-noclean": argClean = false; hasOptArgs = true; break;
                    case "--opt-vol": argVol = true; hasOptArgs = true; break;
                    case "--opt-novol": argVol = false; hasOptArgs = true; break;
                    case "--opt-rmgame": argRm = true; hasOptArgs = true; break;
                    case "--opt-normgame": argRm = false; hasOptArgs = true; break;
                }
            }
        }

        void Win_Loaded(object sender, RoutedEventArgs e)
        {
            elevated = IsAdmin();
            coreExe = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "RobRunSpooferCore.exe");
            reportPath = Path.Combine(Path.GetTempPath(), "spoofer_report.txt");
            footerPath.Text = "Relatório completo: " + reportPath + "   ·   Kernel.sys embutido (resource 120)";
            DetectEnv();

            if (hasOptArgs)
            {
                tgKernel.IsChecked = argMap;
                tgUser.IsChecked = argUser;
                tgClean.IsChecked = argClean;
                tgVol.IsChecked = argVol;
                tgRm.IsChecked = argClean && argRm;
            }
            if (tgClean.IsChecked != true) tgRm.IsChecked = false;
            tgRm.IsEnabled = tgClean.IsChecked == true;

            UpdateHeader();
            UpdateSidebar();

            if (optDemo)
            {
                FillDemo();
                if (!string.IsNullOrEmpty(shotPath)) ScheduleShot();
            }
            else if (optAuto)
            {
                Dispatcher.BeginInvoke(new Action(() => StartRun(optSelf)), DispatcherPriority.ApplicationIdle);
            }
            else if (!string.IsNullOrEmpty(shotPath))
            {
                ScheduleShot();
            }
        }

        void ScheduleShot()
        {
            var st = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(700) };
            st.Tick += (s, ev) => { st.Stop(); TakeShot(shotPath); };
            st.Start();
        }

        

        static bool IsAdmin()
        {
            try
            {
                var id = System.Security.Principal.WindowsIdentity.GetCurrent();
                var p = new System.Security.Principal.WindowsPrincipal(id);
                return p.IsInRole(System.Security.Principal.WindowsBuiltInRole.Administrator);
            }
            catch { return false; }
        }

        static string RegStr(RegistryKey root, string sub, string name)
        {
            try
            {
                using (var k = root.OpenSubKey(sub))
                {
                    if (k == null) return null;
                    return k.GetValue(name) as string;
                }
            }
            catch { return null; }
        }

        void DetectEnv()
        {
            string steam = RegStr(Registry.CurrentUser, @"Software\Valve\Steam", "SteamPath");
            if (string.IsNullOrEmpty(steam)) steam = RegStr(Registry.LocalMachine, @"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath");
            if (string.IsNullOrEmpty(steam) && File.Exists(@"C:\Program Files (x86)\Steam\steam.exe")) steam = @"C:\Program Files (x86)\Steam";
            steamFound = !string.IsNullOrEmpty(steam) && File.Exists(Path.Combine(steam, "steam.exe"));
            if (steamFound)
            {
                gameFound = File.Exists(Path.Combine(steam, @"steamapps\appmanifest_4262460.acf"));
                if (!gameFound)
                {
                    for (char d = 'C'; d <= 'Z'; d++)
                        if (File.Exists(d + @":\SteamLibrary\steamapps\appmanifest_4262460.acf")) { gameFound = true; break; }
                }
                eacFound = Directory.Exists(Path.Combine(steam, @"steamapps\common\Rob Run")) ||
                           File.Exists(@"C:\Program Files (x86)\EasyAntiCheat\EasyAntiCheat.exe");
            }
        }

        void UpdateHeader()
        {
            if (elevated)
            {
                adminPill.Background = Frozen(11, 35, 29);
                adminPill.BorderBrush = Frozen(21, 84, 67);
                adminDot.Fill = BAccent;
                adminTxt.Foreground = BAccent;
                adminTxt.Text = "ADMIN OK";
            }
            else
            {
                adminPill.Background = Frozen(42, 33, 13);
                adminPill.BorderBrush = Frozen(92, 69, 20);
                adminDot.Fill = BAmber;
                adminTxt.Foreground = BAmber;
                adminTxt.Text = "SEM ADMIN · UAC AO RODAR";
            }
        }

        void UpdateSidebar()
        {
            txtPriv.Text = elevated ? "Administrador" : "Sem admin";
            txtPriv.Foreground = elevated ? BAccent : BAmber;
            dotPriv.Fill = elevated ? BAccent : BAmber;

            txtSteam.Text = steamFound ? "Detectado" : "Ausente";
            txtSteam.Foreground = steamFound ? BAccent : BDim;
            dotSteam.Fill = steamFound ? BAccent : BDim;

            txtGame.Text = gameFound ? "Instalado" : "Ausente";
            txtGame.Foreground = gameFound ? BAccent : BDim;
            dotGame.Fill = gameFound ? BAccent : BDim;

            txtEac.Text = eacFound ? "Presente" : "Ausente";
            txtEac.Foreground = eacFound ? BAccent : BDim;
            dotEac.Fill = eacFound ? BAccent : BDim;

            bool k = tgKernel.IsChecked == true, u = tgUser.IsChecked == true, c = tgClean.IsChecked == true;
            txtKernSide.Text = k ? "Kernel ON" : "Kernel OFF";
            txtKernSide.Foreground = k ? BAccent : BDim;
            dotKern.Fill = k ? BAccent : BDim;
            txtCleanSide.Text = c ? "Deep Clean ON" : "Deep Clean OFF";
            txtCleanSide.Foreground = c ? BAccent : BDim;
            dotClean.Fill = c ? BAccent : BDim;
        }

        void Opt_Changed(object sender, RoutedEventArgs e)
        {
            if (tgRm == null) return;
            bool clean = tgClean.IsChecked == true;
            tgRm.IsEnabled = clean;
            if (!clean && tgRm.IsChecked == true) tgRm.IsChecked = false;
            UpdateSidebar();
        }

        void TitleBar_Drag(object sender, MouseButtonEventArgs e)
        {
            if (e.LeftButton == MouseButtonState.Pressed)
            {
                try { win.DragMove(); } catch { }
            }
        }

        

        void Open_Click(object sender, RoutedEventArgs e)
        {
            if (File.Exists(reportPath))
                Process.Start(new ProcessStartInfo(reportPath) { UseShellExecute = true });
            else
                AddInfo("Nenhum relatório ainda · rode o spoofer primeiro");
        }

        void SetBusy(bool busy)
        {
            running = busy;
            btnRun.IsEnabled = !busy;
            btnSelf.IsEnabled = !busy;
            btnOpen.IsEnabled = !busy;
            tgKernel.IsEnabled = !busy;
            tgUser.IsEnabled = !busy;
            tgClean.IsEnabled = !busy;
            tgVol.IsEnabled = !busy;
            tgRm.IsEnabled = !busy && tgClean.IsChecked == true;
            runLabel.Text = busy ? "EXECUTANDO..." : "SPOOF 1-CLICK";
            if (busy) tick.Start(); else tick.Stop();
        }

        void Tick_Tick(object sender, EventArgs e)
        {
            if (!running) { tick.Stop(); return; }
            phase = (phase + 4) % 100;
            double tw = progTrack.ActualWidth;
            if (tw > 10)
            {
                double segW = tw * 0.26;
                progSeg.Width = segW;
                progXf.X = (tw + segW) * phase / 100.0 - segW;
            }
        }

        void StartRun(bool selftest)
        {
            if (running) return;
            if (!selftest && !elevated)
            {
                string exe = Process.GetCurrentProcess().MainModule.FileName;
                var sb = new StringBuilder();
                sb.Append("--elevated --autorun ");
                sb.Append(tgKernel.IsChecked == true ? "--opt-map " : "--opt-nomap ");
                sb.Append(tgUser.IsChecked == true ? "--opt-user " : "--opt-nouser ");
                sb.Append(tgVol.IsChecked == true ? "--opt-vol " : "--opt-novol ");
                sb.Append(tgClean.IsChecked == true ? "--opt-clean " : "--opt-noclean ");
                sb.Append(tgRm.IsChecked == true ? "--opt-rmgame " : "--opt-normgame ");
                try
                {
                    Process.Start(new ProcessStartInfo { FileName = exe, Arguments = sb.ToString(), Verb = "runas", UseShellExecute = true });
                    win.Close();
                }
                catch
                {
                    AddData("Elevação", "", "UAC cancelado ou recusado", 2, "ERRO");
                }
                return;
            }
            if (!File.Exists(coreExe))
            {
                AddData("Core", "", "RobRunSpooferCore.exe não encontrado na pasta do app", 2, "ERRO");
                return;
            }

            rows.Clear();
            pairs.Clear();
            legacyLines.Clear();
            emptyState.Visibility = Visibility.Collapsed;
            changes = 0; cleaned = 0; verified = 0; monitored = 0; done = false; rc = 0; phase = 0;
            ranSelftest = selftest;
            t0 = DateTime.Now;

            statHwid.Text = "0"; statHwid.Foreground = BAccent;
            statFiles.Text = "0"; statFiles.Foreground = BBlue;
            bool willKernel = selftest || tgKernel.IsChecked == true;
            statKernel.Text = willKernel ? "RODANDO" : "—";
            statKernel.Foreground = willKernel ? BAccent : BDim;
            statTime.Text = "..."; statTime.Foreground = BAccent; statTimeSub.Text = "em execução";
            txtStatus.Text = "Executando..."; txtStatus.Foreground = BAccent;
            txtSummary.Text = "aplicando alterações e coletando identidades..."; txtSummary.Foreground = BAccent;
            progSeg.Background = (Brush)Resources["AccentGrad"];
            SetBusy(true);

            var sb2 = new StringBuilder();
            if (selftest) sb2.Append("--selftest");
            else
            {
                sb2.Append("--elevated ");
                if (tgKernel.IsChecked == true) sb2.Append("--map ");
                if (tgUser.IsChecked == true) sb2.Append("--user ");
                if (tgClean.IsChecked == true || tgRm.IsChecked == true) sb2.Append("--clean ");
                if (tgRm.IsChecked == true && tgClean.IsChecked == true) sb2.Append("--remove-game ");
                if (tgVol.IsChecked == true) sb2.Append("--volume ");
            }
            string args = sb2.ToString();

            Task.Run(() =>
            {
                int code = 0;
                try
                {
                    var psi = new ProcessStartInfo
                    {
                        FileName = coreExe,
                        Arguments = args,
                        UseShellExecute = false,
                        RedirectStandardOutput = true,
                        RedirectStandardError = true,
                        CreateNoWindow = true,
                        StandardOutputEncoding = new UTF8Encoding(false),
                        StandardErrorEncoding = new UTF8Encoding(false),
                        WorkingDirectory = AppDomain.CurrentDomain.BaseDirectory
                    };
                    using (var p = new Process { StartInfo = psi })
                    {
                        p.OutputDataReceived += (s, ev) =>
                        {
                            if (ev.Data == null) return;
                            string line = ev.Data;
                            Dispatcher.BeginInvoke(new Action(() => Ingest(line)));
                        };
                        p.ErrorDataReceived += (s, ev) => { };
                        p.Start();
                        p.BeginOutputReadLine();
                        p.BeginErrorReadLine();
                        p.WaitForExit();
                        code = p.ExitCode;
                    }
                }
                catch (Exception ex)
                {
                    string msg = ex.Message;
                    Dispatcher.BeginInvoke(new Action(() => AddData("Core", "", "falha ao iniciar: " + msg, 2, "ERRO")));
                    code = 1;
                }
                Dispatcher.BeginInvoke(new Action(() => Finish(code)));
            });
        }

        void Finish(int code)
        {
            rc = code;
            done = true;
            FlushOutputs();
            SetBusy(false);
            double secs = (DateTime.Now - t0).TotalSeconds;
            statTime.Text = secs.ToString("0.0") + "s";
            statTime.Foreground = BAmber;
            statTimeSub.Text = "duração da execução";
            statHwid.Text = changes.ToString();
            statFiles.Text = cleaned.ToString();
            txtStatus.Text = (code == 0 ? "Concluído" : "Falhou") + " · " + secs.ToString("0.0") + "s";
            txtStatus.Foreground = code == 0 ? BAccent : BRed;

            progSeg.Width = Math.Max(1, progTrack.ActualWidth - 2);
            progXf.X = 0;
            progSeg.Background = code == 0 ? (Brush)Resources["AccentGrad"] : BRed;

            if (ranSelftest)
            {
                statKernel.Text = code == 0 ? "OK" : "FALHOU";
                statKernel.Foreground = code == 0 ? BAccent : BRed;
            }
            else if (tgKernel.IsChecked == true)
            {
                bool kok = code == 0;
                foreach (var r in rows) if (r.Item == "Kernel.sys") kok = r.Status == "OK";
                statKernel.Text = kok ? "OK" : "FALHOU";
                statKernel.Foreground = kok ? BAccent : BRed;
            }
            else
            {
                statKernel.Text = "—";
                statKernel.Foreground = BDim;
            }
            UpdateSummary();
            if (tableScroll != null) tableScroll.ScrollToVerticalOffset(0);
            if (!string.IsNullOrEmpty(shotPath)) ScheduleShot();
        }

        void FlushOutputs()
        {
            if (pairs.Count > 0)
            {
                AddPairRows();
            }
            else
            {
                var buffered = new List<string>(legacyLines);
                legacyLines.Clear();
                foreach (var l in buffered) LegacyIngest(l);
            }
        }

        void UpdateSummary()
        {
            string s;
            if (pairs.Count > 0)
            {
                s = changes + " identidade(s) alterada(s)";
                if (verified > 0) s += " · " + verified + " verificada(s)";
                if (cleaned > 0) s += " · " + cleaned + " arquivo(s) limpo(s)";
            }
            else
            {
                bool u = !ranSelftest && changes > 0;
                bool c = cleaned > 0;
                if (u && c) s = changes + " HWID · " + cleaned + " arquivo(s) limpo(s)";
                else if (u) s = changes + " HWID rotacionado(s)";
                else if (c) s = cleaned + " arquivo(s) limpo(s)";
                else s = rc == 0 ? "concluído" : "falhou";
            }
            txtSummary.Text = s;
            txtSummary.Foreground = rc == 0 ? BAccent : BRed;
        }

        

        void AddRow(RowVm r)
        {
            rows.Add(r);
            if (emptyState != null) emptyState.Visibility = Visibility.Collapsed;
            if (running && tableScroll != null) tableScroll.ScrollToEnd();
        }

        void AddSection(string title)
        {
            AddRow(new RowVm
            {
                Section = title.ToUpperInvariant(), Item = "", Before = "", After = "", Status = "",
                SectionVis = Visibility.Visible, InfoVis = Visibility.Collapsed, DataVis = Visibility.Collapsed
            });
        }

        void AddInfo(string text)
        {
            AddRow(new RowVm
            {
                Info = text, Item = "", Before = "", After = "", Status = "",
                SectionVis = Visibility.Collapsed, InfoVis = Visibility.Visible, DataVis = Visibility.Collapsed
            });
        }

        void AddData(string item, string before, string after, int st, string status = null)
        {
            if (status == null) status = st == 0 ? "OK" : (st == 1 ? "AVISO" : "ERRO");
            Brush bg, fg, af;
            switch (status)
            {
                case "ALTERADO":
                    bg = BOkBg; fg = BAccent; af = BText; break;
                case "VERIFICADO":
                    bg = BBlueBg; fg = BBlue; af = BText; break;
                case "MONITORADO":
                    bg = BWarnBg; fg = BAmber; af = BAmber; break;
                case "N/D":
                    bg = BNeuBg; fg = BDim; af = BDim; break;
                case "OK":
                    bg = BOkBg; fg = BAccent; af = BText; break;
                case "AVISO":
                    bg = BWarnBg; fg = BAmber; af = BAmber; break;
                case "ERRO":
                    bg = BErrBg; fg = BRed; af = BRed; break;
                case "NENHUM":
                    bg = BNeuBg; fg = BMuted; af = BDim; break;
                default:
                    bg = BNeuBg; fg = BMuted; af = (st == 3 ? BDim : BText); break;
            }
            var r = new RowVm
            {
                Item = item, Before = before, After = after, Status = status,
                BeforeFull = before, AfterFull = after,
                SectionVis = Visibility.Collapsed, InfoVis = Visibility.Collapsed, DataVis = Visibility.Visible,
                StatusBg = bg, StatusFg = fg, AfterFg = af
            };
            AddRow(r);
        }

        

        void AddPairRows()
        {
            changes = 0; verified = 0; monitored = 0;
            var groups = new List<string>();
            var byGroup = new Dictionary<string, List<string[]>>();
            foreach (var p in pairs)
            {
                if (!byGroup.ContainsKey(p[0])) { byGroup[p[0]] = new List<string[]>(); groups.Add(p[0]); }
                byGroup[p[0]].Add(p);
                if (p[4] == "ALTERADO") changes++;
                else if (p[4] == "VERIFICADO") verified++;
                else if (p[4] == "MONITORADO") monitored++;
            }
            var ordered = new List<string>();
            foreach (var g in GroupOrder) if (byGroup.ContainsKey(g)) ordered.Add(g);
            foreach (var g in groups) if (!ordered.Contains(g)) ordered.Add(g);

            int start = rows.Count;
            foreach (var g in ordered)
            {
                AddSection(g);
                foreach (var p in byGroup[g])
                {
                    string status = p[4];
                    int st = status == "ALTERADO" ? 0 : (status == "N/D" ? 3 : 1);
                    AddData(p[1], p[2], p[3], st, status);
                }
            }
            
            
            var tail = new List<RowVm>();
            for (int i = start; i < rows.Count; i++) tail.Add(rows[i]);
            for (int i = rows.Count - 1; i >= start; i--) rows.RemoveAt(i);
            for (int i = 0; i < tail.Count; i++) rows.Insert(i, tail[i]);
        }

        static bool Starts(string s, string p) { return s.StartsWith(p, StringComparison.Ordinal); }

        void HandlePair(string line)
        {
            string[] parts = line.Split('|');
            if (parts.Length < 6) return;
            pairs.Add(new[] { parts[1], parts[2], parts[3], parts[4], parts[5] });
        }

        static bool IsLegacyIdentity(string line)
        {
            return Starts(line, "guid ") || Starts(line, "multi ") || Starts(line, "binary ") ||
                   Starts(line, "edid ") || Starts(line, "nic ") || Starts(line, "smbios: ") ||
                   Starts(line, "service winmgmt") || Starts(line, "volume ") ||
                   Starts(line, "biosreg ") || Starts(line, "compname:") ||
                   Starts(line, "productid:") || Starts(line, "diskid ");
        }

        static void SplitColon(string r, out string a, out string b, string sep = ":")
        {
            int c = r.IndexOf(sep, StringComparison.Ordinal);
            if (c < 0) { a = r.Trim(); b = ""; return; }
            a = r.Substring(0, c).Trim();
            b = r.Substring(c + sep.Length).Trim();
        }

        

        void Ingest(string raw)
        {
            foreach (string rawLine in raw.Split('\n'))
            {
                string line = rawLine.Trim();
                if (line.Length == 0) continue;
                if (line == "[user] rotation start" || line == "[clean] start") continue;

                if (Starts(line, "PAIR|")) { HandlePair(line); continue; }
                if (IsLegacyIdentity(line)) { legacyLines.Add(line); continue; }

                if (Starts(line, "== ") && line.EndsWith(" =="))
                {
                    AddSection(line.Substring(3, line.Length - 6));
                    continue;
                }
                if (Starts(line, "clean fail "))
                {
                    string name, val; SplitColon(line.Substring(11), out name, out val);
                    AddData("Limpeza · " + name, "", val, 1, "AVISO");
                    continue;
                }
                if (Starts(line, "clean "))
                {
                    string what, val; SplitColon(line.Substring(6), out what, out val);
                    if (what.Length > 0)
                    {
                        int st = val.IndexOf("nada", StringComparison.OrdinalIgnoreCase) >= 0 ? 3 : 0;
                        string label = what; string before = "presente";
                        if (what == "steam") { label = "Steam · app 4262460"; before = "caches / userdata"; }
                        else if (what == "temp") { label = "Temp"; before = "arquivos temporários"; }
                        else if (what == "prefetch") { label = "Prefetch"; before = "entradas do jogo"; }
                        else if (what == "crashdumps") { label = "CrashDumps"; before = "dumps do jogo"; }
                        else if (what == "WER") { label = "Relatórios WER"; before = "erros do jogo/EAC"; }
                        else if (what == "EAC ProgramData") { label = "EAC · logs"; before = "logs em ProgramData"; }
                        else if (what == "recent") { label = "Atalhos recentes"; before = "links do jogo"; }
                        else if (what == "MuiCache") { label = "MuiCache"; before = "nomes do app"; }
                        else if (what == "AppCompat") { label = "Compat Assistant"; before = "store de compatibilidade"; }
                        else if (what == "BAM") { label = "BAM · execução"; before = "histórico de execução"; }
                        else if (what == "FeatureUsage") { label = "FeatureUsage"; before = "AppSwitched"; }
                        else if (Starts(what, "reg ")) { label = "Registro · " + what.Substring(4); before = "chave presente"; }
                        AddData(label, before, val, st, st == 3 ? "NENHUM" : "OK");
                        continue;
                    }
                }
                if (Starts(line, "[clean] cleaned="))
                {
                    int cleanedN = 0, failed = 0;
                    var m = Regex.Match(line, @"cleaned=(\d+)\s+failed=(\d+)");
                    if (m.Success) { cleanedN = int.Parse(m.Groups[1].Value); failed = int.Parse(m.Groups[2].Value); }
                    cleaned += cleanedN;
                    AddData("Resumo da limpeza", "", cleanedN + " arquivo(s) removido(s)" + (failed > 0 ? " · " + failed + " em uso" : ""),
                            failed > 0 ? 1 : 0, failed > 0 ? "AVISO" : "OK");
                    continue;
                }
                if (Starts(line, "[user] changes="))
                {
                    int n; int.TryParse(line.Substring(15).Trim(), out n);
                    if (pairs.Count == 0) changes = n;
                    AddData("Resumo user-mode", "", n + " identidade(s) rotacionada(s)", 0);
                    continue;
                }
                if (line == "kernel: OK") { AddData("Kernel.sys", "", "mapeado no kernel", 0); statKernel.Text = "OK"; statKernel.Foreground = BAccent; continue; }
                if (line == "kernel: FALHOU") { AddData("Kernel.sys", "", "falhou · ver log acima", 2, "ERRO"); statKernel.Text = "FALHOU"; statKernel.Foreground = BRed; continue; }
                if (line == "user: OK") { AddData("User-mode HWID", "", "rotação aplicada", 0); continue; }
                if (line == "user: FALHOU") { AddData("User-mode HWID", "", "nenhuma alteração aplicada", 2, "ERRO"); continue; }
                if (line == "clean: OK") { AddData("Cleaner", "", "limpeza concluída", 0); continue; }
                if (line == "clean: PARCIAL") { AddData("Cleaner", "", "alguns arquivos estavam em uso", 1, "AVISO"); continue; }
                if (line == "RESULT=OK") { AddData("Selftest", "", "todos os checks passaram", 0); statKernel.Text = "OK"; statKernel.Foreground = BAccent; continue; }
                if (line == "RESULT=FAIL") { AddData("Selftest", "", "falhou · ver linhas acima", 2, "ERRO"); statKernel.Text = "FALHOU"; statKernel.Foreground = BRed; continue; }
                if (Starts(line, "missing ")) { AddInfo(line.Substring(8) + " · não existe neste sistema (ignorado)"); continue; }
                AddInfo(line);
            }
        }

        void LegacyIngest(string line)
        {
            if (Starts(line, "guid "))
            {
                string name, val; SplitColon(line.Substring(5), out name, out val);
                if (name.Length > 0)
                {
                    string b = val, a = val;
                    int p = val.IndexOf(" -> ", StringComparison.Ordinal);
                    if (p >= 0) { b = val.Substring(0, p); a = val.Substring(p + 4); }
                    AddData(name, b, a, 0);
                    return;
                }
            }
            if (Starts(line, "multi "))
            {
                string name, val; SplitColon(line.Substring(6), out name, out val);
                if (name.Length > 0)
                {
                    string n = val; int sp = n.IndexOf(' ');
                    if (sp > 0) n = n.Substring(0, sp);
                    AddData(name, "valores originais", n + " GUIDs novos", 0);
                    return;
                }
            }
            if (Starts(line, "binary "))
            {
                string name, val; SplitColon(line.Substring(7), out name, out val);
                if (name.Length > 0)
                {
                    string n = val; int p = n.IndexOf("rotated ", StringComparison.Ordinal);
                    if (p >= 0) n = n.Substring(p + 8);
                    int sp = n.IndexOf(' ');
                    if (sp > 0) n = n.Substring(0, sp);
                    AddData(name, "binário original", n + " bytes randomizados", 0);
                    return;
                }
            }
            if (Starts(line, "edid "))
            {
                string name, val; SplitColon(line.Substring(5), out name, out val);
                if (name.Length > 0)
                {
                    int p = val.IndexOf("patched ", StringComparison.Ordinal);
                    if (p >= 0)
                    {
                        string bytes = val.Substring(p + 8).Trim(); int sp = bytes.IndexOf(' ');
                        if (sp > 0) bytes = bytes.Substring(0, sp);
                        AddData("EDID · " + name, "serial do monitor", "serial + checksum (" + bytes + " B)", 0);
                    }
                    else AddData("EDID · " + name, "", val, 0);
                    return;
                }
            }
            if (Starts(line, "nic "))
            {
                string desc, mac; SplitColon(line.Substring(4), out desc, out mac, ": NetworkAddress=");
                if (mac.Length > 0) { AddData(desc, "MAC de fábrica", mac + " (OUI do fabricante)", 0); return; }
            }
            if (line == "smbios: SMBiosData removed") { AddData("SMBIOS · SMBiosData", "cache WMI presente", "removido · WMI reconsulta", 0); return; }
            if (line == "service winmgmt stopped") { AddData("Serviço WMI", "em execução", "winmgmt parado", 0); return; }
            if (Starts(line, "volume "))
            {
                string name, val; SplitColon(line.Substring(7), out name, out val);
                if (name.Length > 0)
                {
                    string b = val, a = val;
                    int ar = val.IndexOf(" -> ", StringComparison.Ordinal);
                    if (ar >= 0)
                    {
                        b = val.Substring(0, ar);
                        if (Starts(b, "serial ")) b = b.Substring(7).Trim();
                        a = val.Substring(ar + 4).Replace(" (applies after reboot)", " · em runtime");
                    }
                    AddData("Volume " + name + ":", b, a, 0);
                    return;
                }
            }
            if (Starts(line, "compname: ")) { AddData("ComputerName", "", line.Substring(10), 0); return; }
            if (Starts(line, "productid: ")) { AddData("ProductId", "", line.Substring(11), 0); return; }
            if (Starts(line, "diskid ")) { AddData("Disk DeviceId", "", line.Substring(7), 0); return; }
            if (Starts(line, "biosreg "))
            {
                string name, val; SplitColon(line.Substring(8), out name, out val);
                AddData("BIOS · " + name, "", val, 0);
                return;
            }
            AddInfo(line);
        }

        void FillDemo()
        {
            emptyState.Visibility = Visibility.Collapsed;
            string[] sample = {
                "== limpando traces (Kefir / EAC / Steam) ==",
                "clean processo: steam.exe encerrado",
                "clean LocalLow\\Kefir: 12 arquivo(s) removido(s)",
                "clean Local\\Kefir: 3 arquivo(s) removido(s)",
                "clean reg HKCU\\Software\\Kefir: chave removida",
                "clean recent: 4 atalho(s) removido(s)",
                "clean MuiCache: 2 entrada(s) removida(s)",
                "clean BAM: 3 registro(s) de execucao removido(s)",
                "clean steam: 4 arquivo(s) · caches/userdata do app 4262460",
                "clean prefetch: 3 entrada(s) removida(s)",
                "clean WER: 2 relatorio(s) removido(s)",
                "[clean] cleaned=26 failed=0",
                "== mapeando Kernel.sys ==",
                "kernel: OK",
                "== user-mode HWID ==",
                "user: OK",
                "PAIR|SISTEMA|ComputerName|DESKTOP-CIWCDNH|DESKTOP-7KQ2M4X|ALTERADO",
                "PAIR|SISTEMA|ActiveComputerName|DESKTOP-CIWCDNH|DESKTOP-7KQ2M4X|ALTERADO",
                "PAIR|SISTEMA|PendingComputerName|DESKTOP-CIWCDNH|DESKTOP-7KQ2M4X|ALTERADO",
                "PAIR|SISTEMA|ProductId|05472-94217-06603-AA782|41836-20754-59210-KP427|ALTERADO",
                "PAIR|SISTEMA|MachineGuid|84733BF3-5C84-40D3-BCC8-CFA89A1B0C75|C1A9E430-77B2-4E51-9D0C-58F2A4B61E77|ALTERADO",
                "PAIR|SISTEMA|HwProfileGuid|{65712ddf-a974-405a-bddd-1ec745998781}|{2f2c8f61-3a8d-4c7e-9f1e-6b7d9c0a1e2f}|ALTERADO",
                "PAIR|SISTEMA|Reg BaseBoardSerial|1FUBCU9PMD9I|7QX4M2P9LKD3|ALTERADO",
                "PAIR|SISTEMA|Reg SystemSerial|M664VE7N6PM1|B8N6R2V9HXQ4|ALTERADO",
                "PAIR|SISTEMA|Reg ChassisSerial|1FUBCU9PMD9I|K2T9W5J8CZF6|ALTERADO",
                "PAIR|SMBIOS / WMI|SMBIOS UUID|4C4C4544-0038-3510-8056-B7C04F4E3732|8F2A61C7-91D4-4B3E-A70C-5D9E24B6F013|ALTERADO",
                "PAIR|SMBIOS / WMI|SMBIOS System Serial|M664VE7N6PM1|B8N6R2V9HXQ4|ALTERADO",
                "PAIR|SMBIOS / WMI|SMBIOS Board Serial|1FUBCU9PMD9I|7QX4M2P9LKD3|ALTERADO",
                "PAIR|SMBIOS / WMI|SMBIOS System|Dell Inc. G5 5090|Zetex Systems Vanta X4|ALTERADO",
                "PAIR|SMBIOS / WMI|SMBIOS Board|Dell Inc. 0DXJD9|Zetex Systems ZX-410|ALTERADO",
                "PAIR|SMBIOS / WMI|SMBIOS BIOS Version|1.4.2 · 2021-03-11|2.9.7 · 2026-08-22|ALTERADO",
                "PAIR|SMBIOS / WMI|RAM Serial|1E4A2C7F|9C0B5D3A|ALTERADO",
                "PAIR|DISCOS E VOLUMES|Disk0 DeviceId|9574edb3e3a845c18ee47e4f8be2bdcd|0c4e8a12f6b34d7e9a1c5f2b7d8e3a60|ALTERADO",
                "PAIR|DISCOS E VOLUMES|Disk1 DeviceId|3b04e215b4794e0cb95920e444d3b979|e17b6c94a2d5410f8b3e7c9d5a2f6e81|ALTERADO",
                "PAIR|DISCOS E VOLUMES|Disk0 Serial|JQUCPWBAI|A7K2M9X4Q1|ALTERADO",
                "PAIR|DISCOS E VOLUMES|Disk1 Serial|JQUCPWBAI|P3N8V6D2R5|ALTERADO",
                "PAIR|DISCOS E VOLUMES|Volume Serial (C:)|4F4FDE09|9A3C71E5|ALTERADO",
                "PAIR|REDE|MAC [0] Ethernet|50:3F:14:5D:F6:E2|00:E0:4C:8A:1F:3B|ALTERADO",
                "PAIR|REDE|NDIS Perm [0] Ethernet|—|00E04C8A1F3B|ALTERADO",
                "PAIR|REDE|IP Local [0] Ethernet|10.0.0.132|10.0.0.132|MONITORADO",
                "PAIR|REDE|IP Público (WAN)|168.90.127.112|168.90.127.112|MONITORADO",
                "PAIR|EDID / GPU|EDID Serial|7NSYH88|9KD3M71|ALTERADO",
            };
            foreach (var s in sample) Ingest(s);
            FlushOutputs();
            done = true; rc = 0;
            statHwid.Text = changes.ToString(); statFiles.Text = "26";
            statKernel.Text = "OK"; statKernel.Foreground = BAccent;
            statTime.Text = "1.8s"; statTime.Foreground = BAmber; statTimeSub.Text = "duração da execução";
            txtStatus.Text = "Concluído · 1.8s"; txtStatus.Foreground = BAccent;
            progSeg.Width = Math.Max(1, progTrack.ActualWidth - 2);
            progXf.X = 0;
            progSeg.Background = (Brush)Resources["AccentGrad"];
            UpdateSummary();
            if (tableScroll != null) tableScroll.ScrollToVerticalOffset(0);
        }

        

        void TakeShot(string path)
        {
            try
            {
                win.UpdateLayout();
                int w = (int)Math.Ceiling(win.ActualWidth);
                int h = (int)Math.Ceiling(win.ActualHeight);
                var dv = new DrawingVisual();
                using (var dc = dv.RenderOpen())
                {
                    var vb = new VisualBrush(win)
                    {
                        Stretch = Stretch.None,
                        AlignmentX = AlignmentX.Left,
                        AlignmentY = AlignmentY.Top
                    };
                    dc.DrawRectangle(vb, null, new Rect(0, 0, w, h));
                }
                var rtb = new RenderTargetBitmap(w, h, 96, 96, PixelFormats.Pbgra32);
                rtb.Render(dv);
                var enc = new PngBitmapEncoder();
                enc.Frames.Add(BitmapFrame.Create(rtb));
                using (var fs = File.Create(path)) enc.Save(fs);
            }
            catch (Exception ex)
            {
                try { File.WriteAllText(path + ".err", ex.ToString()); } catch { }
            }
            win.Close();
        }
    }
}
