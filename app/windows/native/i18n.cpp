#include "i18n.h"
#include <windows.h>
#include <atomic>
#include <string_view>
#include <unordered_map>

namespace ac3 {
namespace i18n {

namespace {

// Order of translations in each entry: en, ja, ko, de, fr, es, it, pt, ru.
// Index 0 in the language list is Simplified Chinese, which uses the key itself.
struct Entry {
    const wchar_t* key;
    const wchar_t* text[9];
};

const Entry kEntries[] = {
    {L" · 低延迟档",
     {L" · Low latency", L" · 低遅延", L" · 저지연", L" · Niedrige Latenz", L" · Faible latence", L" · Baja latencia", L" · Bassa latenza", L" · Baixa latência", L" · Низкая задержка"}},
    {L" · 稳定档",
     {L" · Stable", L" · 安定", L" · 안정", L" · Stabil", L" · Stable", L" · Estable", L" · Stabile", L" · Estável", L" · Стабильный"}},
    {L" · 延迟 --",
     {L" · Latency --", L" · 遅延 --", L" · 지연 --", L" · Latenz --", L" · Latence --", L" · Latencia --", L" · Latenza --", L" · Latência --", L" · Задержка --"}},
    {L" · 延迟 ≈ {0} ms",
     {L" · Latency ≈ {0} ms", L" · 遅延 ≈ {0} ms", L" · 지연 ≈ {0} ms", L" · Latenz ≈ {0} ms", L" · Latence ≈ {0} ms", L" · Latencia ≈ {0} ms", L" · Latenza ≈ {0} ms", L" · Latência ≈ {0} ms", L" · Задержка ≈ {0} мс"}},
    {L"{0} 声道 · {1} kHz",
     {L"{0} ch · {1} kHz", L"{0} ch · {1} kHz", L"{0} ch · {1} kHz", L"{0} Kanäle · {1} kHz", L"{0} canaux · {1} kHz", L"{0} canales · {1} kHz", L"{0} canali · {1} kHz", L"{0} canais · {1} kHz", L"{0} кан. · {1} кГц"}},
    {L"5.1 编码需要至少六声道、48 kHz 的输入设备。推荐按以下顺序配置：\n① Windows 设置 → 系统 → 声音 → 输出，把「CABLE Input (VB-Audio Virtual Cable)」设为默认输出，游戏与系统声音才会送进该虚拟设备；\n② 在「更多声音设置 → 播放」中打开该设备的属性，把默认格式设为 48 kHz，并在「配置扬声器」中把声道设为 5.1 环绕；驱动不支持多声道时，请改用多声道渲染端点的 Loopback；\n③ 回到本软件「音频路由 → 虚拟输入 / 系统回环」，输入选择「CABLE Output (VB-Audio Virtual Cable)」，数字输出选择 HDMI / S/PDIF 设备。\n普通双声道 VB-CABLE 无法提供独立 5.1。",
     {L"5.1 encoding needs an input device with at least six channels at 48 kHz. Configure it as follows:\n① Windows Settings → System → Sound → Output: set \"CABLE Input (VB-Audio Virtual Cable)\" as the default output so game and system audio reaches the virtual device;\n② Open \"More sound settings → Playback\", open that device's properties, set the default format to 48 kHz and the speaker configuration to 5.1 surround; if the driver does not support multichannel, use the loopback of a multichannel render endpoint instead;\n③ Back in this app, open \"Audio routing → Virtual input / System loopback\", choose \"CABLE Output (VB-Audio Virtual Cable)\" as the input and your HDMI / S/PDIF device as the digital output.\nA regular stereo VB-CABLE cannot provide discrete 5.1.",
      L"5.1 エンコードには 6 チャンネル以上・48 kHz の入力デバイスが必要です。次の順で設定してください：\n① Windows の設定 → システム → サウンド → 出力で「CABLE Input (VB-Audio Virtual Cable)」を既定の出力に設定し、ゲームやシステム音声を仮想デバイスへ送ります；\n② 「サウンド設定の詳細 → 再生」でこのデバイスのプロパティを開き、既定の形式を 48 kHz に、スピーカーの構成を 5.1 サラウンドに設定します。ドライバーがマルチチャンネル非対応の場合は、マルチチャンネル再生エンドポイントのループバックを使用してください；\n③ 本ソフトの「オーディオルーティング → 仮想入力 / システムループバック」に戻り、入力に「CABLE Output (VB-Audio Virtual Cable)」、デジタル出力に HDMI / S/PDIF デバイスを選択します。\n通常のステレオ VB-CABLE では独立した 5.1 を提供できません。",
      L"5.1 인코딩에는 6채널 이상, 48 kHz 입력 장치가 필요합니다. 다음 순서로 설정하세요:\n① Windows 설정 → 시스템 → 소리 → 출력에서 \"CABLE Input (VB-Audio Virtual Cable)\"을 기본 출력으로 설정하면 게임 및 시스템 소리가 가상 장치로 전달됩니다;\n② \"사운드 설정 더 보기 → 재생\"에서 해당 장치 속성을 열어 기본 형식을 48 kHz로, 스피커 구성을 5.1 서라운드로 설정하세요. 드라이버가 다채널을 지원하지 않으면 다채널 렌더 엔드포인트의 루프백을 사용하세요;\n③ 이 앱의 \"오디오 라우팅 → 가상 입력 / 시스템 루프백\"으로 돌아와 입력에서 \"CABLE Output (VB-Audio Virtual Cable)\"을, 디지털 출력에서 HDMI / S/PDIF 장치를 선택하세요.\n일반 스테레오 VB-CABLE은 독립 5.1을 제공할 수 없습니다.",
      L"5.1-Encoding erfordert ein Eingabegerät mit mindestens sechs Kanälen bei 48 kHz. So gehen Sie vor:\n① Windows-Einstellungen → System → Sound → Ausgabe: „CABLE Input (VB-Audio Virtual Cable)“ als Standardausgabe festlegen, damit Spiel- und Systemton am virtuellen Gerät ankommen;\n② Unter „Weitere Soundeinstellungen → Wiedergabe“ die Eigenschaften dieses Geräts öffnen, das Standardformat auf 48 kHz und die Lautsprecherkonfiguration auf 5.1-Raumklang setzen; unterstützt der Treiber keine Mehrkanalausgabe, stattdessen das Loopback eines Mehrkanal-Wiedergabe-Endpunkts verwenden;\n③ Zurück in dieser App unter „Audio-Routing → Virtueller Eingang / System-Loopback“ als Eingang „CABLE Output (VB-Audio Virtual Cable)“ und als Digitalausgang das HDMI- / S/PDIF-Gerät wählen.\nEin normales Stereo-VB-CABLE kann kein diskretes 5.1 bereitstellen.",
      L"L'encodage 5.1 nécessite une entrée d'au moins six canaux à 48 kHz. Procédez ainsi :\n① Paramètres Windows → Système → Son → Sortie : définissez « CABLE Input (VB-Audio Virtual Cable) » comme sortie par défaut pour envoyer le son du jeu et du système vers le périphérique virtuel ;\n② Dans « Autres paramètres de son → Lecture », ouvrez les propriétés de ce périphérique, réglez le format par défaut sur 48 kHz et la configuration des haut-parleurs sur 5.1 ; si le pilote ne gère pas le multicanal, utilisez plutôt la boucle d'un point de terminaison de lecture multicanal ;\n③ De retour dans l'application, ouvrez « Routage audio → Entrée virtuelle / Boucle système », choisissez « CABLE Output (VB-Audio Virtual Cable) » en entrée et votre périphérique HDMI / S/PDIF en sortie numérique.\nUn VB-CABLE stéréo ordinaire ne peut pas fournir un 5.1 discret.",
      L"La codificación 5.1 requiere un dispositivo de entrada de al menos seis canales a 48 kHz. Configure así:\n① Configuración de Windows → Sistema → Sonido → Salida: establezca «CABLE Input (VB-Audio Virtual Cable)» como salida predeterminada para que el sonido del juego y del sistema llegue al dispositivo virtual;\n② En «Más ajustes de sonido → Reproducción», abra las propiedades de ese dispositivo, fije el formato predeterminado en 48 kHz y la configuración de altavoces en 5.1; si el controlador no admite multicanal, use el loopback de un punto de reproducción multicanal;\n③ Vuelva a esta aplicación, en «Enrutamiento de audio → Entrada virtual / Bucle del sistema» seleccione «CABLE Output (VB-Audio Virtual Cable)» como entrada y su dispositivo HDMI / S/PDIF como salida digital.\nUn VB-CABLE estéreo normal no puede ofrecer 5.1 discreto.",
      L"La codifica 5.1 richiede un dispositivo di input con almeno sei canali a 48 kHz. Configura così:\n① Impostazioni di Windows → Sistema → Audio → Output: imposta «CABLE Input (VB-Audio Virtual Cable)» come output predefinito, così l'audio di gioco e di sistema arriva al dispositivo virtuale;\n② In «Altre impostazioni audio → Riproduzione» apri le proprietà del dispositivo, imposta il formato predefinito a 48 kHz e la configurazione altoparlanti su 5.1; se il driver non supporta il multicanale, usa il loopback di un endpoint di riproduzione multicanale;\n③ Torna nell'app, in «Routing audio → Ingresso virtuale / Loopback di sistema» scegli «CABLE Output (VB-Audio Virtual Cable)» come input e il tuo dispositivo HDMI / S/PDIF come output digitale.\nUn normale VB-CABLE stereo non può fornire un 5.1 discreto.",
      L"A codificação 5.1 requer um dispositivo de entrada com pelo menos seis canais a 48 kHz. Configure assim:\n① Configurações do Windows → Sistema → Som → Saída: defina «CABLE Input (VB-Audio Virtual Cable)» como saída padrão para que o som do jogo e do sistema chegue ao dispositivo virtual;\n② Em «Mais configurações de som → Reprodução», abra as propriedades desse dispositivo, defina o formato padrão em 48 kHz e a configuração de alto-falantes em 5.1; se o driver não suportar multicanal, use o loopback de um endpoint de reprodução multicanal;\n③ Volte a este aplicativo, em «Roteamento de áudio → Entrada virtual / Loopback do sistema» escolha «CABLE Output (VB-Audio Virtual Cable)» como entrada e o dispositivo HDMI / S/PDIF como saída digital.\nUm VB-CABLE estéreo comum não consegue fornecer 5.1 discreto.",
      L"Для кодирования 5.1 требуется устройство ввода как минимум с шестью каналами и частотой 48 кГц. Настройте так:\n① Параметры Windows → Система → Звук → Выход: выберите «CABLE Input (VB-Audio Virtual Cable)» устройством вывода по умолчанию, чтобы звук игры и системы попадал в виртуальное устройство;\n② В «Дополнительные параметры звука → Воспроизведение» откройте свойства устройства, задайте формат по умолчанию 48 кГц и конфигурацию динамиков 5.1; если драйвер не поддерживает многоканальный режим, используйте loopback многоканальной точки воспроизведения;\n③ Вернитесь в приложение: «Маршрутизация звука → Виртуальный вход / Системный loopback», выберите вход «CABLE Output (VB-Audio Virtual Cable)» и цифровой выход HDMI / S/PDIF.\nОбычный стерео VB-CABLE не обеспечивает дискретный 5.1."}},
    {L"AC-3 / DTS 都有编码及设备缓冲延迟，不承诺 10 ms 内。DTS 使用 C2 编码器；HDMI / S/PDIF 的驱动及功放兼容性需实机验证。",
     {L"AC-3 and DTS both add encoding and device buffering latency, so under 10 ms is not guaranteed. DTS uses the C2 encoder; HDMI / S/PDIF driver and amplifier compatibility must be verified on real hardware.",
      L"AC-3 / DTS はいずれもエンコードとデバイスバッファによる遅延があり、10 ms 以内を保証しません。DTS は C2 エンコーダーを使用します。HDMI / S/PDIF のドライバーおよびアンプとの互換性は実機での検証が必要です。",
      L"AC-3와 DTS 모두 인코딩 및 장치 버퍼 지연이 있어 10 ms 이내를 보장하지 않습니다. DTS는 C2 인코더를 사용합니다. HDMI / S/PDIF 드라이버 및 앰프 호환성은 실제 장치에서 확인해야 합니다.",
      L"AC-3 und DTS verursachen beide Kodierungs- und Gerätepufferlatenz; unter 10 ms werden nicht garantiert. DTS verwendet den C2-Encoder; Treiber- und Verstärkerkompatibilität von HDMI / S/PDIF muss an echter Hardware geprüft werden.",
      L"AC-3 et DTS ajoutent tous deux une latence d'encodage et de tampon de l'appareil ; moins de 10 ms n'est pas garanti. DTS utilise l'encodeur C2 ; la compatibilité des pilotes et amplis HDMI / S/PDIF doit être vérifiée sur du matériel réel.",
      L"AC-3 y DTS añaden latencia de codificación y de búfer del dispositivo, por lo que no se garantiza menos de 10 ms. DTS usa el codificador C2; la compatibilidad de controladores y amplificadores HDMI / S/PDIF debe verificarse en hardware real.",
      L"AC-3 e DTS aggiungono entrambi latenza di codifica e di buffer del dispositivo, quindi non è garantito un valore inferiore a 10 ms. DTS usa l'encoder C2; la compatibilità di driver e amplificatori HDMI / S/PDIF va verificata su hardware reale.",
      L"AC-3 e DTS adicionam latência de codificação e de buffer do dispositivo, portanto menos de 10 ms não é garantido. O DTS usa o codificador C2; a compatibilidade de drivers e amplificadores HDMI / S/PDIF deve ser verificada em hardware real.",
      L"AC-3 и DTS добавляют задержку кодирования и буферизации устройства, поэтому менее 10 мс не гарантируется. В DTS используется кодировщик C2; совместимость драйверов и усилителей HDMI / S/PDIF необходимо проверять на реальном оборудовании."}},
    {L"PCM  →  编码  →  IEC 61937",
     {L"PCM  →  Encode  →  IEC 61937", L"PCM  →  エンコード  →  IEC 61937", L"PCM  →  인코딩  →  IEC 61937", L"PCM  →  Kodieren  →  IEC 61937", L"PCM  →  Encodage  →  IEC 61937", L"PCM  →  Codificar  →  IEC 61937", L"PCM  →  Codifica  →  IEC 61937", L"PCM  →  Codificar  →  IEC 61937", L"PCM  →  Кодирование  →  IEC 61937"}},
    {L"Solo：仅保留该声道，仍从原扬声器位置输出；再次点击恢复全部",
     {L"Solo: keep only this channel, still output at its original speaker position; click again to restore all",
      L"Solo：このチャンネルのみを残し、元のスピーカー位置で出力します。もう一度クリックすると全チャンネルに戻ります",
      L"Solo: 이 채널만 유지하며 원래 스피커 위치로 출력합니다. 다시 클릭하면 모두 복원됩니다",
      L"Solo: nur diesen Kanal beibehalten, weiterhin an der ursprünglichen Lautsprecherposition ausgeben; erneut klicken, um alle wiederherzustellen",
      L"Solo : ne conserver que ce canal, toujours diffusé sur son haut-parleur d'origine ; cliquez à nouveau pour tout restaurer",
      L"Solo: conservar solo este canal, todavía en su posición de altavoz original; vuelve a hacer clic para restaurar todos",
      L"Solo: mantieni solo questo canale, sempre sulla posizione altoparlante originale; fai di nuovo clic per ripristinare tutto",
      L"Solo: manter apenas este canal, ainda na posição original do alto-falante; clique novamente para restaurar todos",
      L"Solo: оставить только этот канал, вывод по-прежнему на исходную позицию динамика; нажмите ещё раз, чтобы вернуть все"}},
    {L"安装虚拟声卡驱动 ›",
     {L"Install virtual audio driver ›", L"仮想オーディオドライバーをインストール ›", L"가상 오디오 드라이버 설치 ›", L"Virtuellen Audiotreiber installieren ›", L"Installer le pilote audio virtuel ›", L"Instalar controlador de audio virtual ›", L"Installa driver audio virtuale ›", L"Instalar driver de áudio virtual ›", L"Установить виртуальный аудиодрайвер ›"}},
    {L"保存",
     {L"Save", L"保存", L"저장", L"Speichern", L"Enregistrer", L"Guardar", L"Salva", L"Salvar", L"Сохранить"}},
    {L"保存的输出设备当前不可用，请重新选择。",
     {L"The saved output device is currently unavailable. Please select another one.",
      L"保存された出力デバイスは現在利用できません。もう一度選択してください。",
      L"저장된 출력 장치를 현재 사용할 수 없습니다. 다시 선택하세요.",
      L"Das gespeicherte Ausgabegerät ist derzeit nicht verfügbar. Bitte erneut auswählen.",
      L"Le périphérique de sortie enregistré est actuellement indisponible. Veuillez en sélectionner un autre.",
      L"El dispositivo de salida guardado no está disponible actualmente. Seleccione otro.",
      L"Il dispositivo di output salvato non è attualmente disponibile. Selezionane un altro.",
      L"O dispositivo de saída salvo está indisponível no momento. Selecione outro.",
      L"Сохранённое устройство вывода сейчас недоступно. Выберите другое."}},
    {L"保存的输入设备当前不可用，请重新选择；不会自动切换设备。",
     {L"The saved input device is currently unavailable. Please select another one; devices are not switched automatically.",
      L"保存された入力デバイスは現在利用できません。もう一度選択してください（自動で切り替わりません）。",
      L"저장된 입력 장치를 현재 사용할 수 없습니다. 다시 선택하세요. 장치가 자동으로 전환되지는 않습니다.",
      L"Das gespeicherte Eingabegerät ist derzeit nicht verfügbar. Bitte erneut auswählen; Geräte werden nicht automatisch gewechselt.",
      L"Le périphérique d'entrée enregistré est actuellement indisponible. Veuillez en sélectionner un autre ; les périphériques ne sont pas changés automatiquement.",
      L"El dispositivo de entrada guardado no está disponible actualmente. Seleccione otro; los dispositivos no se cambian automáticamente.",
      L"Il dispositivo di input salvato non è attualmente disponibile. Selezionane un altro; i dispositivi non vengono cambiati automaticamente.",
      L"O dispositivo de entrada salvo está indisponível no momento. Selecione outro; os dispositivos não são trocados automaticamente.",
      L"Сохранённое устройство ввода сейчас недоступно. Выберите другое; автоматическое переключение устройств не выполняется."}},
    {L"保存设置失败：{0}",
     {L"Failed to save settings: {0}", L"設定の保存に失敗しました：{0}", L"설정 저장 실패: {0}", L"Einstellungen konnten nicht gespeichert werden: {0}", L"Échec de l'enregistrement des paramètres : {0}", L"No se pudo guardar la configuración: {0}", L"Salvataggio impostazioni non riuscito: {0}", L"Falha ao salvar configurações: {0}", L"Не удалось сохранить настройки: {0}"}},
    {L"本软件不内置 VB-CABLE 驱动。请点击下方按钮，在默认浏览器中打开 VB-CABLE 官方下载页面，自行下载并以管理员身份安装驱动，安装完成后重启电脑。随后在主界面“音频路由 → 虚拟输入 / 系统回环”中选择“CABLE Output (VB-Audio Virtual Cable)”，并在 Windows 声音设置中将要采集的播放设备（游戏/系统声音）设为“CABLE Input (VB-Audio Virtual Cable)”。",
     {L"This app does not bundle the VB-CABLE driver. Click the button below to open the official VB-CABLE download page in your default browser, download and install the driver as administrator, then restart your computer. In the main window, select \"CABLE Output (VB-Audio Virtual Cable)\" under \"Audio routing → Virtual input / System loopback\", and set the playback device to capture (game/system sound) to \"CABLE Input (VB-Audio Virtual Cable)\" in Windows sound settings.",
      L"本ソフトには VB-CABLE ドライバーは同梱されていません。下のボタンをクリックして既定のブラウザーで VB-CABLE 公式ダウンロードページを開き、ご自身でダウンロードして管理者としてドライバーをインストールし、完了後に PC を再起動してください。その後、メイン画面の「オーディオルーティング → 仮想入力 / システムループバック」で「CABLE Output (VB-Audio Virtual Cable)」を選択し、Windows のサウンド設定でキャプチャする再生デバイス（ゲーム/システム音）を「CABLE Input (VB-Audio Virtual Cable)」に設定してください。",
      L"이 소프트웨어에는 VB-CABLE 드라이버가 포함되어 있지 않습니다. 아래 버튼을 클릭해 기본 브라우저에서 VB-CABLE 공식 다운로드 페이지를 열고 직접 다운로드한 뒤 관리자 권한으로 드라이버를 설치하고 컴퓨터를 다시 시작하세요. 그런 다음 기본 화면의 \"오디오 라우팅 → 가상 입력 / 시스템 루프백\"에서 \"CABLE Output (VB-Audio Virtual Cable)\"을 선택하고, Windows 소리 설정에서 캡처할 재생 장치(게임/시스템 소리)를 \"CABLE Input (VB-Audio Virtual Cable)\"으로 설정하세요.",
      L"Diese App enthält keinen VB-CABLE-Treiber. Klicken Sie auf die Schaltfläche unten, um die offizielle VB-CABLE-Downloadseite im Standardbrowser zu öffnen, laden Sie den Treiber herunter, installieren Sie ihn als Administrator und starten Sie den Computer neu. Wählen Sie anschließend im Hauptfenster unter „Audio-Routing → Virtueller Eingang / System-Loopback“ die Option „CABLE Output (VB-Audio Virtual Cable)“ und setzen Sie in den Windows-Soundeinstellungen das aufzunehmende Wiedergabegerät (Spiel-/Systemton) auf „CABLE Input (VB-Audio Virtual Cable)“.",
      L"Cette application n'intègre pas le pilote VB-CABLE. Cliquez sur le bouton ci-dessous pour ouvrir la page de téléchargement officielle de VB-CABLE dans votre navigateur par défaut, téléchargez et installez le pilote en tant qu'administrateur, puis redémarrez l'ordinateur. Ensuite, dans la fenêtre principale, sélectionnez « CABLE Output (VB-Audio Virtual Cable) » sous « Routage audio → Entrée virtuelle / Boucle système », et dans les paramètres son Windows, définissez le périphérique de lecture à capturer (son du jeu/système) sur « CABLE Input (VB-Audio Virtual Cable) ».",
      L"Esta aplicación no incluye el controlador VB-CABLE. Haga clic en el botón de abajo para abrir la página oficial de descarga de VB-CABLE en su navegador predeterminado, descargue e instale el controlador como administrador y reinicie el equipo. Después, en la ventana principal, seleccione \"CABLE Output (VB-Audio Virtual Cable)\" en \"Enrutamiento de audio → Entrada virtual / Bucle del sistema\" y, en la configuración de sonido de Windows, establezca el dispositivo de reproducción que se va a capturar (sonido del juego/sistema) en \"CABLE Input (VB-Audio Virtual Cable)\".",
      L"Questa applicazione non include il driver VB-CABLE. Fai clic sul pulsante qui sotto per aprire la pagina di download ufficiale di VB-CABLE nel browser predefinito, scarica e installa il driver come amministratore, quindi riavvia il computer. Poi, nella finestra principale, seleziona \"CABLE Output (VB-Audio Virtual Cable)\" in \"Routing audio → Ingresso virtuale / Loopback di sistema\" e, nelle impostazioni audio di Windows, imposta il dispositivo di riproduzione da acquisire (audio di gioco/sistema) su \"CABLE Input (VB-Audio Virtual Cable)\".",
      L"Este aplicativo não inclui o driver VB-CABLE. Clique no botão abaixo para abrir a página oficial de download do VB-CABLE no navegador padrão, baixe e instale o driver como administrador e reinicie o computador. Em seguida, na janela principal, selecione \"CABLE Output (VB-Audio Virtual Cable)\" em \"Roteamento de áudio → Entrada virtual / Loopback do sistema\" e, nas configurações de som do Windows, defina o dispositivo de reprodução a capturar (som do jogo/sistema) como \"CABLE Input (VB-Audio Virtual Cable)\".",
      L"Это приложение не содержит драйвер VB-CABLE. Нажмите кнопку ниже, чтобы открыть официальную страницу загрузки VB-CABLE в браузере по умолчанию, скачайте и установите драйвер от имени администратора, затем перезагрузите компьютер. После этого в главном окне выберите «CABLE Output (VB-Audio Virtual Cable)» в разделе «Маршрутизация звука → Виртуальный вход / Системный loopback», а в настройках звука Windows задайте для захватываемого устройства воспроизведения (звук игры/системы) значение «CABLE Input (VB-Audio Virtual Cable)»."}},
    {L"编码格式",
     {L"Codec", L"エンコード形式", L"인코딩 형식", L"Codec-Format", L"Format d'encodage", L"Formato de codificación", L"Formato di codifica", L"Formato de codificação", L"Формат кодека"}},
    {L"查看输出",
     {L"View output", L"出力を表示", L"출력 보기", L"Ausgang anzeigen", L"Voir la sortie", L"Ver salida", L"Vedi output", L"Ver saída", L"Показать выход"}},
    {L"查看输入",
     {L"View input", L"入力を表示", L"입력 보기", L"Eingang anzeigen", L"Voir l'entrée", L"Ver entrada", L"Vedi input", L"Ver entrada", L"Показать вход"}},
    {L"错误",
     {L"Error", L"エラー", L"오류", L"Fehler", L"Erreur", L"Error", L"Errore", L"Erro", L"Ошибка"}},
    {L"错误 {0}",
     {L"Error {0}", L"エラー {0}", L"오류 {0}", L"Fehler {0}", L"Erreur {0}", L"Error {0}", L"Errore {0}", L"Erro {0}", L"Ошибка {0}"}},
    {L"打开 AC3-DTS Bridge",
     {L"Open AC3-DTS Bridge", L"AC3-DTS Bridge を開く", L"AC3-DTS Bridge 열기", L"AC3-DTS Bridge öffnen", L"Ouvrir AC3-DTS Bridge", L"Abrir AC3-DTS Bridge", L"Apri AC3-DTS Bridge", L"Abrir AC3-DTS Bridge", L"Открыть AC3-DTS Bridge"}},
    {L"打开 VB-CABLE 官方下载页面",
     {L"Open the official VB-CABLE download page", L"VB-CABLE 公式ダウンロードページを開く", L"VB-CABLE 공식 다운로드 페이지 열기", L"Offizielle VB-CABLE-Downloadseite öffnen", L"Ouvrir la page de téléchargement officielle de VB-CABLE", L"Abrir la página oficial de descarga de VB-CABLE", L"Apri la pagina ufficiale di download di VB-CABLE", L"Abrir a página oficial de download do VB-CABLE", L"Открыть официальную страницу загрузки VB-CABLE"}},
    {L"打开 Windows 声音设置",
     {L"Open Windows sound settings", L"Windows のサウンド設定を開く", L"Windows 소리 설정 열기", L"Windows-Soundeinstellungen öffnen", L"Ouvrir les paramètres son de Windows", L"Abrir la configuración de sonido de Windows", L"Apri le impostazioni audio di Windows", L"Abrir as configurações de som do Windows", L"Открыть настройки звука Windows"}},
    {L"待机",
     {L"Idle", L"待機中", L"대기", L"Bereit", L"En veille", L"En espera", L"In attesa", L"Em espera", L"Ожидание"}},
    {L"当前输出设备不支持所选格式",
     {L"The current output device does not support the selected format", L"現在の出力デバイスは選択した形式に対応していません", L"현재 출력 장치가 선택한 형식을 지원하지 않습니다", L"Das aktuelle Ausgabegerät unterstützt das gewählte Format nicht", L"Le périphérique de sortie actuel ne prend pas en charge le format sélectionné", L"El dispositivo de salida actual no admite el formato seleccionado", L"Il dispositivo di output attuale non supporta il formato selezionato", L"O dispositivo de saída atual não suporta o formato selecionado", L"Текущее устройство вывода не поддерживает выбранный формат"}},
    {L"当前引擎不支持低延迟档，请从系统托盘退出旧版，再重新启动新版程序。",
     {L"The current engine does not support the low-latency profile. Exit the old version from the system tray, then restart the new version.",
      L"現在のエンジンは低遅延モードに対応していません。システムトレイから旧バージョンを終了し、新しいバージョンを再起動してください。",
      L"현재 엔진은 저지연 모드를 지원하지 않습니다. 시스템 트레이에서 이전 버전을 종료한 뒤 새 버전을 다시 시작하세요.",
      L"Die aktuelle Engine unterstützt das Niedriglatenzprofil nicht. Beenden Sie die alte Version über das Systemtray und starten Sie die neue Version neu.",
      L"Le moteur actuel ne prend pas en charge le profil faible latence. Quittez l'ancienne version depuis la zone de notification, puis relancez la nouvelle version.",
      L"El motor actual no admite el perfil de baja latencia. Salga de la versión antigua desde la bandeja del sistema y reinicie la nueva versión.",
      L"Il motore attuale non supporta il profilo a bassa latenza. Esci dalla versione precedente dall'area di notifica, quindi riavvia la nuova versione.",
      L"O mecanismo atual não suporta o perfil de baixa latência. Saia da versão antiga pela bandeja do sistema e reinicie a nova versão.",
      L"Текущий движок не поддерживает профиль низкой задержки. Завершите старую версию через системный трей и перезапустите новую версию."}},
    {L"登录时仅托盘启动并自动直通",
     {L"Start only in tray and passthrough automatically at sign-in", L"ログイン時はトレイのみ起動し自動パススルー", L"로그인 시 트레이만 시작하고 자동 패스스루", L"Bei Anmeldung nur im Tray starten und automatisch durchleiten", L"Démarrer uniquement dans la zone de notification et activer le passthrough automatiquement", L"Iniciar solo en la bandeja y activar passthrough automáticamente al iniciar sesión", L"Avvia solo nell'area di notifica e attiva passthrough automaticamente all'accesso", L"Iniciar apenas na bandeja e ativar passthrough automaticamente ao entrar", L"Запуск только в трее и авто-passthrough при входе"}},
    {L"登录时启动",
     {L"Start at sign-in", L"ログイン時に起動", L"로그인 시 시작", L"Bei Anmeldung starten", L"Démarrer à l'ouverture de session", L"Iniciar al iniciar sesión", L"Avvia all'accesso", L"Iniciar ao entrar", L"Запуск при входе в систему"}},
    {L"等待引擎停止超时",
     {L"Timed out waiting for the engine to stop", L"エンジンの停止待ちがタイムアウトしました", L"엔진 중지 대기 시간이 초과되었습니다", L"Zeitüberschreitung beim Warten auf das Beenden der Engine", L"Délai dépassé en attendant l'arrêt du moteur", L"Se agotó el tiempo de espera para detener el motor", L"Timeout in attesa dell'arresto del motore", L"Tempo esgotado aguardando o mecanismo parar", L"Тайм-аут ожидания остановки движка"}},
    {L"等待引擎响应超时",
     {L"Timed out waiting for the engine response", L"エンジンの応答待ちがタイムアウトしました", L"엔진 응답 대기 시간이 초과되었습니다", L"Zeitüberschreitung beim Warten auf die Engine-Antwort", L"Délai dépassé en attendant la réponse du moteur", L"Se agotó el tiempo de espera de respuesta del motor", L"Timeout in attesa della risposta del motore", L"Tempo esgotado aguardando resposta do mecanismo", L"Тайм-аут ожидания ответа движка"}},
    {L"低延迟模式（AC3 / DTS，实验）",
     {L"Low-latency mode (AC3 / DTS, experimental)", L"低遅延モード（AC3 / DTS、実験的）", L"저지연 모드 (AC3 / DTS, 실험적)", L"Niedriglatenzmodus (AC3 / DTS, experimentell)", L"Mode faible latence (AC3 / DTS, expérimental)", L"Modo de baja latencia (AC3 / DTS, experimental)", L"Modalità a bassa latenza (AC3 / DTS, sperimentale)", L"Modo de baixa latência (AC3 / DTS, experimental)", L"Режим низкой задержки (AC3 / DTS, экспериментально)"}},
    {L"点击清除该声道的输出过载记忆",
     {L"Click to clear the output overload memory for this channel", L"クリックするとこのチャンネルの出力オーバーロード記録を消去します", L"클릭하여 이 채널의 출력 오버로드 기록 지우기", L"Klicken, um die Übersteuerungserinnerung dieses Kanals zu löschen", L"Cliquez pour effacer la mémoire de saturation de sortie de ce canal", L"Haga clic para borrar el registro de sobrecarga de salida de este canal", L"Fai clic per cancellare la memoria di sovraccarico dell'output di questo canale", L"Clique para limpar a memória de sobrecarga da saída deste canal", L"Нажмите, чтобы сбросить запись перегрузки выхода этого канала"}},
    {L"读取引擎失败：{0}",
     {L"Failed to read from the engine: {0}", L"エンジンの読み取りに失敗しました：{0}", L"엔진 읽기 실패: {0}", L"Lesen von der Engine fehlgeschlagen: {0}", L"Échec de lecture depuis le moteur : {0}", L"Error al leer del motor: {0}", L"Lettura dal motore non riuscita: {0}", L"Falha ao ler do mecanismo: {0}", L"Ошибка чтения из движка: {0}"}},
    {L"多声道输入",
     {L"Multichannel input", L"マルチチャンネル入力", L"다채널 입력", L"Mehrkanal-Eingang", L"Entrée multicanal", L"Entrada multicanal", L"Ingresso multicanale", L"Entrada multicanal", L"Многоканальный вход"}},
    {L"复制诊断",
     {L"Copy diagnostics", L"診断情報をコピー", L"진단 복사", L"Diagnose kopieren", L"Copier les diagnostics", L"Copiar diagnóstico", L"Copia diagnostica", L"Copiar diagnóstico", L"Копировать диагностику"}},
    {L"管理 Windows 登录启动",
     {L"Manage Windows startup apps", L"Windows のスタートアップを管理", L"Windows 시작 프로그램 관리", L"Windows-Autostart verwalten", L"Gérer le démarrage de Windows", L"Administrar el inicio de Windows", L"Gestisci avvio di Windows", L"Gerenciar inicialização do Windows", L"Управление автозагрузкой Windows"}},
    {L"监听电平",
     {L"Monitor levels", L"レベルをモニター", L"레벨 모니터링", L"Pegel überwachen", L"Surveiller les niveaux", L"Supervisar niveles", L"Monitora livelli", L"Monitorar níveis", L"Мониторинг уровня"}},
    {L"监听中",
     {L"Monitoring", L"モニター中", L"모니터링 중", L"Überwachung", L"Surveillance", L"Supervisando", L"Monitoraggio", L"Monitorando", L"Мониторинг"}},
    {L"仅监听输入电平",
     {L"Monitoring input levels only", L"入力レベルのみモニター中", L"입력 레벨만 모니터링 중", L"Nur Eingangspegel werden überwacht", L"Surveillance des niveaux d'entrée uniquement", L"Supervisando solo los niveles de entrada", L"Monitoraggio solo dei livelli di ingresso", L"Monitorando apenas os níveis de entrada", L"Мониторинг только уровня входа"}},
    {L"开启后，登录时不弹出主界面，使用已保存的设备和格式自动直通；可从系统托盘恢复窗口。",
     {L"When enabled, the main window stays hidden at sign-in and passthrough starts automatically with the saved device and format; restore the window from the system tray.",
      L"有効にすると、ログイン時にメイン画面を表示せず、保存済みのデバイスと形式で自動パススルーします。ウィンドウはシステムトレイから復元できます。",
      L"활성화하면 로그인 시 기본 화면을 표시하지 않고 저장된 장치와 형식으로 자동 패스스루합니다. 시스템 트레이에서 창을 복원할 수 있습니다.",
      L"Wenn aktiviert, bleibt das Hauptfenster bei der Anmeldung ausgeblendet und die Durchleitung startet automatisch mit dem gespeicherten Gerät und Format; das Fenster lässt sich über das Systemtray wiederherstellen.",
      L"Si activé, la fenêtre principale reste masquée à l'ouverture de session et le passthrough démarre automatiquement avec l'appareil et le format enregistrés ; la fenêtre peut être restaurée depuis la zone de notification.",
      L"Si está activado, la ventana principal permanece oculta al iniciar sesión y el passthrough se inicia automáticamente con el dispositivo y el formato guardados; la ventana se puede restaurar desde la bandeja del sistema.",
      L"Se attivato, la finestra principale resta nascosta all'accesso e il passthrough parte automaticamente con il dispositivo e il formato salvati; la finestra può essere ripristinata dall'area di notifica.",
      L"Se ativado, a janela principal fica oculta ao entrar e o passthrough inicia automaticamente com o dispositivo e o formato salvos; a janela pode ser restaurada pela bandeja do sistema.",
      L"Если включено, главное окно не показывается при входе, а passthrough запускается автоматически с сохранённым устройством и форматом; окно можно восстановить из системного трея."}},
    {L"开始直通",
     {L"Start passthrough", L"パススルー開始", L"패스스루 시작", L"Durchleitung starten", L"Démarrer le passthrough", L"Iniciar passthrough", L"Avvia passthrough", L"Iniciar passthrough", L"Запустить passthrough"}},
    {L"连接引擎…",
     {L"Connecting to engine…", L"エンジンに接続中…", L"엔진에 연결 중…", L"Verbindung zur Engine…", L"Connexion au moteur…", L"Conectando al motor…", L"Connessione al motore…", L"Conectando ao mecanismo…", L"Подключение к движку…"}},
    {L"连接引擎超时",
     {L"Engine connection timed out", L"エンジンへの接続がタイムアウトしました", L"엔진 연결 시간이 초과되었습니다", L"Zeitüberschreitung bei der Engine-Verbindung", L"Délai dépassé pour la connexion au moteur", L"Se agotó el tiempo de conexión con el motor", L"Timeout di connessione al motore", L"Tempo esgotado na conexão com o mecanismo", L"Тайм-аут подключения к движку"}},
    {L"没有可用设备",
     {L"No devices available", L"利用可能なデバイスがありません", L"사용 가능한 장치가 없습니다", L"Keine Geräte verfügbar", L"Aucun périphérique disponible", L"No hay dispositivos disponibles", L"Nessun dispositivo disponibile", L"Nenhum dispositivo disponível", L"Нет доступных устройств"}},
    {L"配置版本、编码格式或声道映射无效",
     {L"Invalid config version, codec format, or channel mapping", L"設定のバージョン、エンコード形式、またはチャンネルマッピングが無効です", L"구성 버전, 인코딩 형식 또는 채널 매핑이 잘못되었습니다", L"Ungültige Konfigurationsversion, Codec-Format oder Kanalzuordnung", L"Version de configuration, format d'encodage ou mappage des canaux non valide", L"Versión de configuración, formato de codificación o asignación de canales no válidos", L"Versione configurazione, formato di codifica o mappatura canali non validi", L"Versão de configuração, formato de codificação ou mapeamento de canais inválido", L"Недопустимая версия конфигурации, формат кодека или сопоставление каналов"}},
    {L"配置无法读取，已保留原文件：{0}",
     {L"Configuration could not be read; the original file was kept: {0}", L"設定を読み取れませんでした。元のファイルは保持されています：{0}", L"구성을 읽을 수 없습니다. 원본 파일은 유지됩니다: {0}", L"Konfiguration konnte nicht gelesen werden; die Originaldatei wurde beibehalten: {0}", L"Impossible de lire la configuration ; le fichier d'origine a été conservé : {0}", L"No se pudo leer la configuración; se conservó el archivo original: {0}", L"Impossibile leggere la configurazione; il file originale è stato conservato: {0}", L"Não foi possível ler a configuração; o arquivo original foi mantido: {0}", L"Не удалось прочитать конфигурацию; исходный файл сохранён: {0}"}},
    {L"文件过大或无法读取",
     {L"File is too large or unreadable", L"ファイルが大きすぎるか、読み取れません", L"파일이 너무 크거나 읽을 수 없습니다", L"Datei ist zu groß oder nicht lesbar", L"Fichier trop volumineux ou illisible", L"El archivo es demasiado grande o ilegible", L"File troppo grande o illeggibile", L"Arquivo muito grande ou ilegível", L"Файл слишком большой или не читается"}},
    {L"启动后自动开启直通",
     {L"Start passthrough automatically after launch", L"起動後に自動でパススルーを開始", L"시작 후 자동으로 패스스루 시작", L"Nach dem Start automatisch Durchleitung aktivieren", L"Activer le passthrough automatiquement au démarrage", L"Activar passthrough automáticamente tras iniciar", L"Attiva automaticamente il passthrough all'avvio", L"Ativar passthrough automaticamente após iniciar", L"Автоматически включать passthrough после запуска"}},
    {L"启动与连接",
     {L"Startup & connection", L"起動と接続", L"시작 및 연결", L"Start & Verbindung", L"Démarrage et connexion", L"Inicio y conexión", L"Avvio e connessione", L"Início e conexão", L"Запуск и подключение"}},
    {L"切换格式失败：{0}",
     {L"Failed to switch format: {0}", L"形式の切り替えに失敗しました：{0}", L"형식 전환 실패: {0}", L"Formatwechsel fehlgeschlagen: {0}", L"Échec du changement de format : {0}", L"Error al cambiar de formato: {0}", L"Cambio formato non riuscito: {0}", L"Falha ao alternar formato: {0}", L"Не удалось переключить формат: {0}"}},
    {L"请稍候…",
     {L"Please wait…", L"お待ちください…", L"잠시만 기다려 주세요…", L"Bitte warten…", L"Veuillez patienter…", L"Espere…", L"Attendere…", L"Aguarde…", L"Подождите…"}},
    {L"请输入六个不同的 1–32 声道编号。",
     {L"Enter six different channel numbers from 1 to 32.", L"1～32 の異なるチャンネル番号を 6 つ入力してください。", L"1–32 사이의 서로 다른 채널 번호 여섯 개를 입력하세요.", L"Geben Sie sechs verschiedene Kanalnummern von 1 bis 32 ein.", L"Saisissez six numéros de canal différents de 1 à 32.", L"Introduzca seis números de canal diferentes del 1 al 32.", L"Inserisci sei numeri di canale diversi da 1 a 32.", L"Insira seis números de canal diferentes de 1 a 32.", L"Введите шесть разных номеров каналов от 1 до 32."}},
    {L"请选择可用的输入与数字输出",
     {L"Select an available input and digital output", L"利用可能な入力とデジタル出力を選択してください", L"사용 가능한 입력과 디지털 출력을 선택하세요", L"Wählen Sie einen verfügbaren Eingang und digitalen Ausgang", L"Sélectionnez une entrée disponible et une sortie numérique", L"Seleccione una entrada disponible y una salida digital", L"Seleziona un ingresso disponibile e un'uscita digitale", L"Selecione uma entrada disponível e uma saída digital", L"Выберите доступный вход и цифровой выход"}},
    {L"请选择数字输出",
     {L"Select a digital output", L"デジタル出力を選択してください", L"디지털 출력을 선택하세요", L"Digitalen Ausgang wählen", L"Sélectionnez une sortie numérique", L"Seleccione una salida digital", L"Seleziona un'uscita digitale", L"Selecione uma saída digital", L"Выберите цифровой выход"}},
    {L"取消",
     {L"Cancel", L"キャンセル", L"취소", L"Abbrechen", L"Annuler", L"Cancelar", L"Annulla", L"Cancelar", L"Отмена"}},
    {L"缺少 AC3DTSBridgeEngine.exe，请使用完整发布目录",
     {L"AC3DTSBridgeEngine.exe is missing; use the complete release folder", L"AC3DTSBridgeEngine.exe が見つかりません。完全なリリースフォルダーを使用してください", L"AC3DTSBridgeEngine.exe가 없습니다. 전체 배포 폴더를 사용하세요", L"AC3DTSBridgeEngine.exe fehlt; verwenden Sie den vollständigen Release-Ordner", L"AC3DTSBridgeEngine.exe est manquant ; utilisez le dossier de version complet", L"Falta AC3DTSBridgeEngine.exe; use la carpeta de lanzamiento completa", L"AC3DTSBridgeEngine.exe mancante; usa la cartella di rilascio completa", L"AC3DTSBridgeEngine.exe ausente; use a pasta de lançamento completa", L"Отсутствует AC3DTSBridgeEngine.exe; используйте полный каталог выпуска"}},
    {L"日志文件夹",
     {L"Logs folder", L"ログフォルダー", L"로그 폴더", L"Protokollordner", L"Dossier des journaux", L"Carpeta de registros", L"Cartella log", L"Pasta de logs", L"Папка журналов"}},
    {L"设备就绪，点击开始",
     {L"Device ready, click to start", L"デバイスの準備完了、クリックして開始", L"장치 준비 완료, 클릭하여 시작", L"Gerät bereit, zum Starten klicken", L"Périphérique prêt, cliquez pour démarrer", L"Dispositivo listo, haga clic para iniciar", L"Dispositivo pronto, fai clic per iniziare", L"Dispositivo pronto, clique para iniciar", L"Устройство готово, нажмите для запуска"}},
    {L"设备中断后尝试重新连接",
     {L"Try to reconnect after device interruption", L"デバイス切断後に再接続を試みる", L"장치 연결이 끊기면 다시 연결 시도", L"Nach Geräteunterbrechung erneut verbinden", L"Tenter de se reconnecter après une interruption du périphérique", L"Reintentar conexión tras interrupción del dispositivo", L"Tenta di riconnettere dopo l'interruzione del dispositivo", L"Tentar reconectar após interrupção do dispositivo", L"Пытаться переподключиться после сбоя устройства"}},
    {L"设置",
     {L"Settings", L"設定", L"설정", L"Einstellungen", L"Paramètres", L"Configuración", L"Impostazioni", L"Configurações", L"Настройки"}},
    {L"声道控制失败：{0}",
     {L"Channel control failed: {0}", L"チャンネル制御に失敗しました：{0}", L"채널 제어 실패: {0}", L"Kanalsteuerung fehlgeschlagen: {0}", L"Échec du contrôle des canaux : {0}", L"Error de control de canales: {0}", L"Controllo canali non riuscito: {0}", L"Falha no controle de canais: {0}", L"Ошибка управления каналами: {0}"}},
    {L"实时管线延迟估计：输入采集到对应 IEC 码流包开始输出，包含采集、排队、编码处理及输出缓冲；不含功放解码和扬声器延迟。无有效时间戳时显示 --。",
     {L"Real-time pipeline latency estimate: from input capture to the corresponding IEC bitstream packet starting output, including capture, queuing, encoding, and output buffering; excludes amplifier decoding and speaker latency. Shows -- when no valid timestamp is available.",
      L"リアルタイムのパイプライン遅延推定：入力キャプチャから対応する IEC ビットストリームパケットの出力開始まで。キャプチャ、キューイング、エンコード処理、出力バッファを含み、アンプのデコードとスピーカー遅延は含みません。有効なタイムスタンプがない場合は -- を表示します。",
      L"실시간 파이프라인 지연 추정: 입력 캡처부터 해당 IEC 비트스트림 패킷 출력 시작까지이며 캡처, 대기열, 인코딩 처리 및 출력 버퍼링을 포함합니다. 앰프 디코딩과 스피커 지연은 제외합니다. 유효한 타임스탬프가 없으면 --를 표시합니다.",
      L"Echtzeit-Schätzung der Pipeline-Latenz: von der Eingangsaufnahme bis zum Beginn der Ausgabe des zugehörigen IEC-Bitstream-Pakets, einschließlich Aufnahme, Warteschlange, Kodierung und Ausgangspufferung; ohne Verstärkerdekodierung und Lautsprecherlatenz. Ohne gültigen Zeitstempel wird -- angezeigt.",
      L"Estimation en temps réel de la latence du pipeline : de la capture d'entrée au début de sortie du paquet de flux binaire IEC correspondant, incluant capture, mise en file, encodage et tampon de sortie ; hors décodage de l'ampli et latence des haut-parleurs. Affiche -- sans horodatage valide.",
      L"Estimación en tiempo real de la latencia del canal: desde la captura de entrada hasta el inicio de salida del paquete de flujo de bits IEC correspondiente, incluyendo captura, cola, codificación y búfer de salida; excluye la decodificación del amplificador y la latencia de los altavoces. Muestra -- si no hay una marca de tiempo válida.",
      L"Stima in tempo reale della latenza della pipeline: dalla cattura dell'input all'inizio dell'output del pacchetto bitstream IEC corrispondente, inclusi cattura, accodamento, codifica e buffering di output; esclusi decodifica dell'amplificatore e latenza degli altoparlanti. Mostra -- se non è disponibile un timestamp valido.",
      L"Estimativa em tempo real da latência do pipeline: da captura da entrada ao início da saída do pacote de bitstream IEC correspondente, incluindo captura, fila, codificação e buffer de saída; exclui a decodificação do amplificador e a latência dos alto-falantes. Mostra -- quando não há carimbo de tempo válido.",
      L"Оценка задержки конвейера в реальном времени: от захвата входа до начала вывода соответствующего пакета потока IEC, включая захват, очередь, кодирование и буферизацию выхода; без декодирования усилителем и задержки динамиков. Показывает -- при отсутствии действительной метки времени."}},
    {L"输出电平",
     {L"Output levels", L"出力レベル", L"출력 레벨", L"Ausgangspegel", L"Niveaux de sortie", L"Niveles de salida", L"Livelli di output", L"Níveis de saída", L"Уровни выхода"}},
    {L"输入电平",
     {L"Input levels", L"入力レベル", L"입력 레벨", L"Eingangspegel", L"Niveaux d'entrée", L"Niveles de entrada", L"Livelli di input", L"Níveis de entrada", L"Уровни входа"}},
    {L"输入声道映射",
     {L"Input channel mapping", L"入力チャンネルマッピング", L"입력 채널 매핑", L"Eingangskanalzuordnung", L"Mappage des canaux d'entrée", L"Asignación de canales de entrada", L"Mappatura canali di input", L"Mapeamento de canais de entrada", L"Сопоставление входных каналов"}},
    {L"数字输出 · HDMI / S/PDIF",
     {L"Digital output · HDMI / S/PDIF", L"デジタル出力 · HDMI / S/PDIF", L"디지털 출력 · HDMI / S/PDIF", L"Digitalausgang · HDMI / S/PDIF", L"Sortie numérique · HDMI / S/PDIF", L"Salida digital · HDMI / S/PDIF", L"Uscita digitale · HDMI / S/PDIF", L"Saída digital · HDMI / S/PDIF", L"Цифровой выход · HDMI / S/PDIF"}},
    {L"刷新",
     {L"Refresh", L"更新", L"새로 고침", L"Aktualisieren", L"Actualiser", L"Actualizar", L"Aggiorna", L"Atualizar", L"Обновить"}},
    {L"停止监听",
     {L"Stop monitoring", L"モニター停止", L"모니터링 중지", L"Überwachung beenden", L"Arrêter la surveillance", L"Detener supervisión", L"Interrompi monitoraggio", L"Parar monitoramento", L"Остановить мониторинг"}},
    {L"停止直通",
     {L"Stop passthrough", L"パススルー停止", L"패스스루 중지", L"Durchleitung beenden", L"Arrêter le passthrough", L"Detener passthrough", L"Interrompi passthrough", L"Parar passthrough", L"Остановить passthrough"}},
    {L"停止直通后可切换，下次开始生效。缩小稳态成包队列与预填等待，降低 AC3 和 DTS 延迟；编码音质参数不变。重负载时更容易断音，出现欠载后本次会话自动用稳定档恢复。仅支持小缓冲录制输入；首次会先发送静音预热，实际降幅以顶部数值为准。",
     {L"Can be toggled after stopping passthrough and takes effect on the next start. Shrinks the steady-state packet queue and prefill wait to reduce AC3 and DTS latency; audio quality parameters stay unchanged. Dropouts are more likely under heavy load; after an underrun this session automatically recovers with the stable profile. Only supports small-buffer recording inputs; the first start sends silent prefill, and the actual reduction is shown at the top.",
      L"パススルー停止後に切り替え可能で、次回の開始時に有効になります。定常時のパケットキューとプリフィル待ちを縮小し、AC3 と DTS の遅延を低減します。エンコード音質パラメーターは変わりません。高負荷時は音切れしやすく、アンダーランが発生するとこのセッションは自動的に安定モードで復帰します。小バッファの録音入力のみ対応し、初回は無音のプリフィルを送信します。実際の低減量は上部の数値を参照してください。",
      L"패스스루를 중지한 후 전환할 수 있으며 다음 시작 시 적용됩니다. 정상 상태의 패킷 대기열과 사전 채우기 대기를 줄여 AC3 및 DTS 지연을 낮춥니다. 인코딩 음질 매개변수는 변경되지 않습니다. 부하가 높으면 끊김이 더 쉬우며 언더런이 발생하면 이 세션은 안정 모드로 자동 복구됩니다. 작은 버퍼의 녹음 입력만 지원하며 처음에는 무음 사전 채우기를 보냅니다. 실제 감소량은 상단 수치를 기준으로 합니다.",
      L"Nach dem Beenden der Durchleitung umschaltbar, wirksam beim nächsten Start. Verkleinert die Paketwarteschlange im Beharrungszustand und die Vorabfüll-Wartezeit, um AC3- und DTS-Latenz zu senken; die Kodierungs-Qualitätsparameter bleiben unverändert. Bei hoher Last sind Aussetzer wahrscheinlicher; nach einem Underrun erholt sich diese Sitzung automatisch mit dem stabilen Profil. Nur Aufnahmeeingänge mit kleinem Puffer werden unterstützt; beim ersten Start wird eine Stille-Vorabfüllung gesendet, die tatsächliche Reduzierung zeigt der Wert oben.",
      L"Activable après l'arrêt du passthrough et effectif au prochain démarrage. Réduit la file de paquets en régime établi et l'attente de préremplissage pour baisser la latence AC3 et DTS ; les paramètres de qualité d'encodage ne changent pas. Les coupures sont plus probables sous forte charge ; après un sous-remplissage, cette session récupère automatiquement avec le profil stable. Prend en charge uniquement les entrées d'enregistrement à petit tampon ; le premier démarrage envoie un préremplissage silencieux, la réduction réelle est indiquée en haut.",
      L"Se puede cambiar tras detener el passthrough y se aplica en el siguiente inicio. Reduce la cola de paquetes en régimen estable y la espera de prellenado para bajar la latencia de AC3 y DTS; los parámetros de calidad de codificación no cambian. Los cortes son más probables con carga alta; tras una falta de datos, esta sesión se recupera automáticamente con el perfil estable. Solo admite entradas de grabación con búfer pequeño; el primer inicio envía un prellenado silencioso y la reducción real se muestra arriba.",
      L"Attivabile dopo l'arresto del passthrough e valido dal successivo avvio. Riduce la coda di pacchetti a regime e l'attesa di preriempimento per abbassare la latenza AC3 e DTS; i parametri di qualità della codifica non cambiano. Con carico elevato sono più probabili interruzioni; dopo un underrun questa sessione recupera automaticamente con il profilo stabile. Supporta solo ingressi di registrazione con buffer piccolo; al primo avvio invia un preriempimento silenzioso e la riduzione reale è mostrata in alto.",
      L"Pode ser alternado após parar o passthrough e entra em vigor na próxima inicialização. Reduz a fila de pacotes em regime estável e a espera de pré-preenchimento para diminuir a latência de AC3 e DTS; os parâmetros de qualidade de codificação não mudam. Interrupções são mais prováveis sob carga alta; após um underrun, esta sessão se recupera automaticamente com o perfil estável. Suporta apenas entradas de gravação com buffer pequeno; a primeira inicialização envia pré-preenchimento silencioso e a redução real é mostrada no topo.",
      L"Можно переключать после остановки passthrough, применяется при следующем запуске. Уменьшает очередь пакетов в установившемся режиме и ожидание предварительного заполнения, снижая задержку AC3 и DTS; параметры качества кодирования не меняются. При высокой нагрузке вероятны прерывания звука; после недополнения сессия автоматически восстанавливается в стабильном профиле. Поддерживаются только входы записи с малым буфером; при первом запуске отправляется тишина для предзаполнения, фактическое снижение показано вверху."}},
    {L"退出",
     {L"Exit", L"終了", L"종료", L"Beenden", L"Quitter", L"Salir", L"Esci", L"Sair", L"Выход"}},
    {L"拖动电平表上的推子调整增益（±12 dB）；双击归零",
     {L"Drag a fader on the meter to adjust gain (±12 dB); double-click to reset to 0", L"レベルメーターのフェーダーをドラッグしてゲインを調整（±12 dB）、ダブルクリックで 0 に戻します", L"레벨 미터의 페이더를 드래그하여 게인 조정(±12 dB), 두 번 클릭하면 0으로 초기화", L"Fader am Pegelanzeiger ziehen, um die Verstärkung anzupassen (±12 dB); Doppelklick setzt auf 0 zurück", L"Faites glisser un fader du vumètre pour régler le gain (±12 dB) ; double-cliquez pour remettre à 0", L"Arrastre un fader del medidor para ajustar la ganancia (±12 dB); doble clic para restablecer a 0", L"Trascina un fader del misuratore per regolare il guadagno (±12 dB); doppio clic per azzerare", L"Arraste um fader do medidor para ajustar o ganho (±12 dB); clique duas vezes para zerar", L"Перетаскивайте фейдер на индикаторе для регулировки усиления (±12 дБ); двойной щелчок сбрасывает на 0"}},
    {L"无法初始化 Direct2D",
     {L"Failed to initialize Direct2D", L"Direct2D を初期化できません", L"Direct2D를 초기화할 수 없습니다", L"Direct2D konnte nicht initialisiert werden", L"Impossible d'initialiser Direct2D", L"No se pudo inicializar Direct2D", L"Impossibile inizializzare Direct2D", L"Falha ao inicializar o Direct2D", L"Не удалось инициализировать Direct2D"}},
    {L"无法初始化 Direct3D 设备",
     {L"Failed to initialize the Direct3D device", L"Direct3D デバイスを初期化できません", L"Direct3D 장치를 초기화할 수 없습니다", L"Direct3D-Gerät konnte nicht initialisiert werden", L"Impossible d'initialiser le périphérique Direct3D", L"No se pudo inicializar el dispositivo Direct3D", L"Impossibile inizializzare il dispositivo Direct3D", L"Falha ao inicializar o dispositivo Direct3D", L"Не удалось инициализировать устройство Direct3D"}},
    {L"无法初始化 DirectComposition",
     {L"Failed to initialize DirectComposition", L"DirectComposition を初期化できません", L"DirectComposition을 초기화할 수 없습니다", L"DirectComposition konnte nicht initialisiert werden", L"Impossible d'initialiser DirectComposition", L"No se pudo inicializar DirectComposition", L"Impossibile inizializzare DirectComposition", L"Falha ao inicializar o DirectComposition", L"Не удалось инициализировать DirectComposition"}},
    {L"无法初始化 DirectWrite",
     {L"Failed to initialize DirectWrite", L"DirectWrite を初期化できません", L"DirectWrite를 초기화할 수 없습니다", L"DirectWrite konnte nicht initialisiert werden", L"Impossible d'initialiser DirectWrite", L"No se pudo inicializar DirectWrite", L"Impossibile inizializzare DirectWrite", L"Falha ao inicializar o DirectWrite", L"Не удалось инициализировать DirectWrite"}},
    {L"无法初始化 WIC 图像编码器",
     {L"Failed to initialize the WIC image encoder", L"WIC 画像エンコーダーを初期化できません", L"WIC 이미지 인코더를 초기화할 수 없습니다", L"WIC-Bildencoder konnte nicht initialisiert werden", L"Impossible d'initialiser l'encodeur d'images WIC", L"No se pudo inicializar el codificador de imágenes WIC", L"Impossibile inizializzare l'encoder di immagini WIC", L"Falha ao inicializar o codificador de imagens WIC", L"Не удалось инициализировать кодировщик изображений WIC"}},
    {L"无法创建 Direct2D 上下文",
     {L"Failed to create the Direct2D context", L"Direct2D コンテキストを作成できません", L"Direct2D 컨텍스트를 만들 수 없습니다", L"Direct2D-Kontext konnte nicht erstellt werden", L"Impossible de créer le contexte Direct2D", L"No se pudo crear el contexto Direct2D", L"Impossibile creare il contesto Direct2D", L"Falha ao criar o contexto Direct2D", L"Не удалось создать контекст Direct2D"}},
    {L"无法创建 Direct2D 设备",
     {L"Failed to create the Direct2D device", L"Direct2D デバイスを作成できません", L"Direct2D 장치를 만들 수 없습니다", L"Direct2D-Gerät konnte nicht erstellt werden", L"Impossible de créer le périphérique Direct2D", L"No se pudo crear el dispositivo Direct2D", L"Impossibile creare il dispositivo Direct2D", L"Falha ao criar o dispositivo Direct2D", L"Не удалось создать устройство Direct2D"}},
    {L"无法创建 DirectComposition 交换链",
     {L"Failed to create the DirectComposition swap chain", L"DirectComposition スワップチェーンを作成できません", L"DirectComposition 스왑 체인을 만들 수 없습니다", L"DirectComposition-Swapchain konnte nicht erstellt werden", L"Impossible de créer la chaîne d'échange DirectComposition", L"No se pudo crear la cadena de intercambio DirectComposition", L"Impossibile creare la catena di swap DirectComposition", L"Falha ao criar a cadeia de troca DirectComposition", L"Не удалось создать цепочку обмена DirectComposition"}},
    {L"无法创建读取事件",
     {L"Failed to create the read event", L"読み取りイベントを作成できません", L"읽기 이벤트를 만들 수 없습니다", L"Leseereignis konnte nicht erstellt werden", L"Impossible de créer l'événement de lecture", L"No se pudo crear el evento de lectura", L"Impossibile creare l'evento di lettura", L"Falha ao criar o evento de leitura", L"Не удалось создать событие чтения"}},
    {L"无法创建主窗口：{0}",
     {L"Failed to create the main window: {0}", L"メインウィンドウを作成できません：{0}", L"기본 창을 만들 수 없습니다: {0}", L"Hauptfenster konnte nicht erstellt werden: {0}", L"Impossible de créer la fenêtre principale : {0}", L"No se pudo crear la ventana principal: {0}", L"Impossibile creare la finestra principale: {0}", L"Falha ao criar a janela principal: {0}", L"Не удалось создать главное окно: {0}"}},
    {L"无法计算用户标识",
     {L"Failed to compute the user identifier", L"ユーザー識別子を計算できません", L"사용자 식별자를 계산할 수 없습니다", L"Benutzerkennung konnte nicht berechnet werden", L"Impossible de calculer l'identifiant utilisateur", L"No se pudo calcular el identificador de usuario", L"Impossibile calcolare l'identificatore utente", L"Falha ao calcular o identificador do usuário", L"Не удалось вычислить идентификатор пользователя"}},
    {L"无法启动音频引擎：{0}",
     {L"Failed to start the audio engine: {0}", L"オーディオエンジンを起動できません：{0}", L"오디오 엔진을 시작할 수 없습니다: {0}", L"Audio-Engine konnte nicht gestartet werden: {0}", L"Impossible de démarrer le moteur audio : {0}", L"No se pudo iniciar el motor de audio: {0}", L"Impossibile avviare il motore audio: {0}", L"Falha ao iniciar o mecanismo de áudio: {0}", L"Не удалось запустить аудиодвижок: {0}"}},
    {L"无法取得用户 SID",
     {L"Failed to obtain the user SID", L"ユーザー SID を取得できません", L"사용자 SID를 가져올 수 없습니다", L"Benutzer-SID konnte nicht abgerufen werden", L"Impossible d'obtenir le SID de l'utilisateur", L"No se pudo obtener el SID del usuario", L"Impossibile ottenere il SID utente", L"Falha ao obter o SID do usuário", L"Не удалось получить SID пользователя"}},
    {L"无法写入当前用户登录启动设置",
     {L"Failed to write the current user's sign-in startup setting", L"現在のユーザーのログイン起動設定を書き込めません", L"현재 사용자의 로그인 시작 설정을 쓸 수 없습니다", L"Anmeldeautostart-Einstellung des aktuellen Benutzers konnte nicht geschrieben werden", L"Impossible d'écrire le paramètre de démarrage à l'ouverture de session de l'utilisateur actuel", L"No se pudo escribir la configuración de inicio de sesión del usuario actual", L"Impossibile scrivere l'impostazione di avvio all'accesso dell'utente corrente", L"Falha ao gravar a configuração de inicialização ao entrar do usuário atual", L"Не удалось записать параметр автозапуска при входе текущего пользователя"}},
    {L"无法验证引擎进程",
     {L"Failed to verify the engine process", L"エンジンプロセスを検証できません", L"엔진 프로세스를 확인할 수 없습니다", L"Engine-Prozess konnte nicht überprüft werden", L"Impossible de vérifier le processus du moteur", L"No se pudo verificar el proceso del motor", L"Impossibile verificare il processo del motore", L"Falha ao verificar o processo do mecanismo", L"Не удалось проверить процесс движка"}},
    {L"无法验证引擎用户",
     {L"Failed to verify the engine user", L"エンジンのユーザーを検証できません", L"엔진 사용자를 확인할 수 없습니다", L"Engine-Benutzer konnte nicht überprüft werden", L"Impossible de vérifier l'utilisateur du moteur", L"No se pudo verificar el usuario del motor", L"Impossibile verificare l'utente del motore", L"Falha ao verificar o usuário do mecanismo", L"Не удалось проверить пользователя движка"}},
    {L"系统托盘不可用，将保留任务栏入口：无法加载托盘图标",
     {L"System tray unavailable; the taskbar entry will remain: cannot load the tray icon", L"システムトレイを利用できません。タスクバーのエントリを保持します：トレイアイコンを読み込めません", L"시스템 트레이를 사용할 수 없습니다. 작업 표시줄 항목이 유지됩니다: 트레이 아이콘을 불러올 수 없습니다", L"Systemtray nicht verfügbar; der Taskleisteneintrag bleibt: Tray-Symbol kann nicht geladen werden", L"Zone de notification indisponible ; l'entrée de la barre des tâches est conservée : impossible de charger l'icône de notification", L"Bandeja del sistema no disponible; se conservará la entrada de la barra de tareas: no se puede cargar el icono de la bandeja", L"Area di notifica non disponibile; la voce nella barra delle applicazioni verrà mantenuta: impossibile caricare l'icona di notifica", L"Bandeja do sistema indisponível; a entrada da barra de tarefas será mantida: não é possível carregar o ícone da bandeja", L"Системный трей недоступен; запись на панели задач будет сохранена: не удалось загрузить значок трея"}},
    {L"系统托盘不可用，将保留任务栏入口：无法添加托盘图标",
     {L"System tray unavailable; the taskbar entry will remain: cannot add the tray icon", L"システムトレイを利用できません。タスクバーのエントリを保持します：トレイアイコンを追加できません", L"시스템 트레이를 사용할 수 없습니다. 작업 표시줄 항목이 유지됩니다: 트레이 아이콘을 추가할 수 없습니다", L"Systemtray nicht verfügbar; der Taskleisteneintrag bleibt: Tray-Symbol kann nicht hinzugefügt werden", L"Zone de notification indisponible ; l'entrée de la barre des tâches est conservée : impossible d'ajouter l'icône de notification", L"Bandeja del sistema no disponible; se conservará la entrada de la barra de tareas: no se puede añadir el icono de la bandeja", L"Area di notifica non disponibile; la voce nella barra delle applicazioni verrà mantenuta: impossibile aggiungere l'icona di notifica", L"Bandeja do sistema indisponível; a entrada da barra de tarefas será mantida: não é possível adicionar o ícone da bandeja", L"Системный трей недоступен; запись на панели задач будет сохранена: не удалось добавить значок трея"}},
    {L"虚拟输入 / 系统回环",
     {L"Virtual input / System loopback", L"仮想入力 / システムループバック", L"가상 입력 / 시스템 루프백", L"Virtueller Eingang / System-Loopback", L"Entrée virtuelle / Boucle système", L"Entrada virtual / Bucle del sistema", L"Ingresso virtuale / Loopback di sistema", L"Entrada virtual / Loopback do sistema", L"Виртуальный вход / Системный loopback"}},
    {L"虚拟音频驱动（VB-CABLE）",
     {L"Virtual audio driver (VB-CABLE)", L"仮想オーディオドライバー（VB-CABLE）", L"가상 오디오 드라이버 (VB-CABLE)", L"Virtueller Audiotreiber (VB-CABLE)", L"Pilote audio virtuel (VB-CABLE)", L"Controlador de audio virtual (VB-CABLE)", L"Driver audio virtuale (VB-CABLE)", L"Driver de áudio virtual (VB-CABLE)", L"Виртуальный аудиодрайвер (VB-CABLE)"}},
    {L"选择数字输出",
     {L"Select digital output", L"デジタル出力を選択", L"디지털 출력 선택", L"Digitalausgang wählen", L"Sélectionner une sortie numérique", L"Seleccionar salida digital", L"Seleziona uscita digitale", L"Selecionar saída digital", L"Выберите цифровой выход"}},
    {L"选择虚拟多声道输入或渲染端点回环",
     {L"Select a virtual multichannel input or a render endpoint loopback", L"仮想マルチチャンネル入力または再生エンドポイントのループバックを選択", L"가상 다채널 입력 또는 렌더 엔드포인트 루프백 선택", L"Virtuellen Mehrkanal-Eingang oder Loopback eines Wiedergabe-Endpunkts wählen", L"Sélectionnez une entrée multicanal virtuelle ou la boucle d'un point de terminaison de lecture", L"Seleccione una entrada multicanal virtual o el loopback de un punto de reproducción", L"Seleziona un ingresso multicanale virtuale o il loopback di un endpoint di riproduzione", L"Selecione uma entrada multicanal virtual ou o loopback de um endpoint de reprodução", L"Выберите виртуальный многоканальный вход или loopback точки воспроизведения"}},
    {L"选择音频输入",
     {L"Select audio input", L"オーディオ入力を選択", L"오디오 입력 선택", L"Audioeingang wählen", L"Sélectionner une entrée audio", L"Seleccionar entrada de audio", L"Seleziona ingresso audio", L"Selecionar entrada de áudio", L"Выберите аудиовход"}},
    {L"延迟优化",
     {L"Latency optimization", L"遅延の最適化", L"지연 최적화", L"Latenzoptimierung", L"Optimisation de la latence", L"Optimización de latencia", L"Ottimizzazione della latenza", L"Otimização de latência", L"Оптимизация задержки"}},
    {L"音频路由",
     {L"Audio routing", L"オーディオルーティング", L"오디오 라우팅", L"Audio-Routing", L"Routage audio", L"Enrutamiento de audio", L"Routing audio", L"Roteamento de áudio", L"Маршрутизация звука"}},
    {L"引擎不属于当前用户",
     {L"The engine does not belong to the current user", L"エンジンは現在のユーザーに属していません", L"엔진이 현재 사용자의 것이 아닙니다", L"Die Engine gehört nicht zum aktuellen Benutzer", L"Le moteur n'appartient pas à l'utilisateur actuel", L"El motor no pertenece al usuario actual", L"Il motore non appartiene all'utente corrente", L"O mecanismo não pertence ao usuário atual", L"Движок не принадлежит текущему пользователю"}},
    {L"引擎请求失败",
     {L"Engine request failed", L"エンジンのリクエストに失敗しました", L"엔진 요청 실패", L"Engine-Anfrage fehlgeschlagen", L"Échec de la requête au moteur", L"Error en la solicitud al motor", L"Richiesta al motore non riuscita", L"Falha na solicitação ao mecanismo", L"Ошибка запроса к движку"}},
    {L"引擎未连接",
     {L"Engine not connected", L"エンジンに接続されていません", L"엔진에 연결되지 않았습니다", L"Engine nicht verbunden", L"Moteur non connecté", L"Motor no conectado", L"Motore non connesso", L"Mecanismo não conectado", L"Движок не подключён"}},
    {L"引擎响应无法解析：{0}",
     {L"Failed to parse the engine response: {0}", L"エンジンの応答を解析できません：{0}", L"엔진 응답을 구문 분석할 수 없습니다: {0}", L"Engine-Antwort konnte nicht analysiert werden: {0}", L"Impossible d'analyser la réponse du moteur : {0}", L"No se pudo analizar la respuesta del motor: {0}", L"Impossibile analizzare la risposta del motore: {0}", L"Falha ao analisar a resposta do mecanismo: {0}", L"Не удалось разобрать ответ движка: {0}"}},
    {L"引擎消息过大",
     {L"Engine message too large", L"エンジンメッセージが大きすぎます", L"엔진 메시지가 너무 큽니다", L"Engine-Nachricht zu groß", L"Message du moteur trop volumineux", L"Mensaje del motor demasiado grande", L"Messaggio del motore troppo grande", L"Mensagem do mecanismo muito grande", L"Сообщение движка слишком большое"}},
    {L"引擎协议不兼容",
     {L"Incompatible engine protocol", L"エンジンプロトコルに互換性がありません", L"엔진 프로토콜이 호환되지 않습니다", L"Inkompatibles Engine-Protokoll", L"Protocole du moteur incompatible", L"Protocolo del motor incompatible", L"Protocollo del motore incompatibile", L"Protocolo do mecanismo incompatível", L"Несовместимый протокол движка"}},
    {L"引擎写入不完整",
     {L"Incomplete write to the engine", L"エンジンへの書き込みが不完全です", L"엔진 쓰기가 완료되지 않았습니다", L"Unvollständiges Schreiben an die Engine", L"Écriture incomplète vers le moteur", L"Escritura incompleta en el motor", L"Scrittura sul motore incompleta", L"Gravação incompleta no mecanismo", L"Неполная запись в движок"}},
    {L"引擎写入超时",
     {L"Timed out writing to the engine", L"エンジンへの書き込みがタイムアウトしました", L"엔진 쓰기 시간이 초과되었습니다", L"Zeitüberschreitung beim Schreiben an die Engine", L"Délai dépassé lors de l'écriture vers le moteur", L"Se agotó el tiempo de escritura al motor", L"Timeout di scrittura sul motore", L"Tempo esgotado ao gravar no mecanismo", L"Тайм-аут записи в движок"}},
    {L"引擎写入失败：{0}",
     {L"Failed to write to the engine: {0}", L"エンジンへの書き込みに失敗しました：{0}", L"엔진 쓰기 실패: {0}", L"Schreiben an die Engine fehlgeschlagen: {0}", L"Échec d'écriture vers le moteur : {0}", L"Error al escribir en el motor: {0}", L"Scrittura sul motore non riuscita: {0}", L"Falha ao gravar no mecanismo: {0}", L"Ошибка записи в движок: {0}"}},
    {L"引擎已断开",
     {L"Engine disconnected", L"エンジンが切断されました", L"엔진 연결이 끊어졌습니다", L"Engine getrennt", L"Moteur déconnecté", L"Motor desconectado", L"Motore disconnesso", L"Mecanismo desconectado", L"Движок отключён"}},
    {L"引擎已断开，无法切换编码格式",
     {L"Engine disconnected; cannot switch codec format", L"エンジンが切断されたため、エンコード形式を切り替えられません", L"엔진 연결이 끊어져 인코딩 형식을 전환할 수 없습니다", L"Engine getrennt; Codec-Format kann nicht gewechselt werden", L"Moteur déconnecté ; impossible de changer le format d'encodage", L"Motor desconectado; no se puede cambiar el formato de codificación", L"Motore disconnesso; impossibile cambiare il formato di codifica", L"Mecanismo desconectado; não é possível alternar o formato de codificação", L"Движок отключён; невозможно переключить формат кодека"}},
    {L"增益与 Solo 处理前的输入电平（dBFS）",
     {L"Input level before gain and Solo processing (dBFS)", L"ゲインと Solo 処理前の入力レベル（dBFS）", L"게인 및 Solo 처리 전 입력 레벨(dBFS)", L"Eingangspegel vor Verstärkung und Solo-Verarbeitung (dBFS)", L"Niveau d'entrée avant traitement de gain et Solo (dBFS)", L"Nivel de entrada antes del procesamiento de ganancia y Solo (dBFS)", L"Livello di ingresso prima di guadagno e Solo (dBFS)", L"Nível de entrada antes do processamento de ganho e Solo (dBFS)", L"Уровень входа до обработки усилением и Solo (dBFS)"}},
    {L"增益与 Solo 后、编码前的输出 PCM 电平（dBFS）；红线为保持的过载记录",
     {L"Output PCM level after gain and Solo, before encoding (dBFS); the red line is the held overload record", L"ゲインと Solo の後、エンコード前の出力 PCM レベル（dBFS）。赤線は保持されたオーバーロード記録です", L"게인 및 Solo 후, 인코딩 전 출력 PCM 레벨(dBFS); 빨간 선은 유지된 오버로드 기록입니다", L"Ausgabe-PCM-Pegel nach Verstärkung und Solo, vor der Kodierung (dBFS); die rote Linie ist die gehaltene Übersteuerungsaufzeichnung", L"Niveau PCM de sortie après gain et Solo, avant encodage (dBFS) ; la ligne rouge est l'enregistrement de saturation conservé", L"Nivel PCM de salida tras ganancia y Solo, antes de codificar (dBFS); la línea roja es el registro de saturación retenido", L"Livello PCM di output dopo guadagno e Solo, prima della codifica (dBFS); la linea rossa è il record di sovraccarico mantenuto", L"Nível PCM de saída após ganho e Solo, antes da codificação (dBFS); a linha vermelha é o registro de sobrecarga mantido", L"Уровень выходного PCM после усиления и Solo, до кодирования (dBFS); красная линия — сохранённая запись перегрузки"}},
    {L"诊断",
     {L"Diagnostics", L"診断", L"진단", L"Diagnose", L"Diagnostics", L"Diagnóstico", L"Diagnostica", L"Diagnóstico", L"Диагностика"}},
    {L"正在连接音频引擎…",
     {L"Connecting to the audio engine…", L"オーディオエンジンに接続中…", L"오디오 엔진에 연결 중…", L"Verbindung zur Audio-Engine…", L"Connexion au moteur audio…", L"Conectando al motor de audio…", L"Connessione al motore audio…", L"Conectando ao mecanismo de áudio…", L"Подключение к аудиодвижку…"}},
    {L"正在启动",
     {L"Starting", L"起動中", L"시작 중", L"Wird gestartet", L"Démarrage", L"Iniciando", L"Avvio", L"Iniciando", L"Запуск"}},
    {L"正在启动音频设备…",
     {L"Starting audio device…", L"オーディオデバイスを起動中…", L"오디오 장치 시작 중…", L"Audiogerät wird gestartet…", L"Démarrage du périphérique audio…", L"Iniciando dispositivo de audio…", L"Avvio del dispositivo audio…", L"Iniciando dispositivo de áudio…", L"Запуск аудиоустройства…"}},
    {L"正在输出 AC-3",
     {L"Outputting AC-3", L"AC-3 を出力中", L"AC-3 출력 중", L"AC-3 wird ausgegeben", L"Sortie AC-3", L"Emitiendo AC-3", L"Emissione AC-3", L"Emitindo AC-3", L"Вывод AC-3"}},
    {L"正在输出 DTS Core 5.1",
     {L"Outputting DTS Core 5.1", L"DTS Core 5.1 を出力中", L"DTS Core 5.1 출력 중", L"DTS Core 5.1 wird ausgegeben", L"Sortie DTS Core 5.1", L"Emitiendo DTS Core 5.1", L"Emissione DTS Core 5.1", L"Emitindo DTS Core 5.1", L"Вывод DTS Core 5.1"}},
    {L"正在重新连接原设备…",
     {L"Reconnecting the original device…", L"元のデバイスに再接続中…", L"원래 장치에 다시 연결 중…", L"Ursprüngliches Gerät wird erneut verbunden…", L"Reconnexion du périphérique d'origine…", L"Reconectando el dispositivo original…", L"Riconnessione del dispositivo originale…", L"Reconectando o dispositivo original…", L"Повторное подключение исходного устройства…"}},
    {L"直通中",
     {L"Passthrough active", L"パススルー中", L"패스스루 중", L"Durchleitung aktiv", L"Passthrough actif", L"Passthrough activo", L"Passthrough attivo", L"Passthrough ativo", L"Passthrough активен"}},
    {L"重新连接",
     {L"Reconnecting", L"再接続中", L"다시 연결 중", L"Erneut verbinden", L"Reconnexion", L"Reconectando", L"Riconnessione", L"Reconectando", L"Переподключение"}},
    {L"界面语言",
     {L"Interface language", L"表示言語", L"인터페이스 언어", L"Oberflächensprache", L"Langue de l'interface", L"Idioma de la interfaz", L"Lingua dell'interfaccia", L"Idioma da interface", L"Язык интерфейса"}},
    {L"跟随系统（{0}）",
     {L"Follow system ({0})", L"システムに従う（{0}）", L"시스템 설정 따르기 ({0})", L"System folgen ({0})", L"Suivre le système ({0})", L"Seguir el sistema ({0})", L"Segui il sistema ({0})", L"Seguir o sistema ({0})", L"Как в системе ({0})"}},
};

const std::unordered_map<std::wstring_view, const Entry*>& indexMap() {
    static const std::unordered_map<std::wstring_view, const Entry*> map = [] {
        std::unordered_map<std::wstring_view, const Entry*> m;
        for (const Entry& entry : kEntries) m.emplace(entry.key, &entry);
        return m;
    }();
    return map;
}

const std::vector<LanguageOption>& options() {
    static const std::vector<LanguageOption> list = {
        {L"zh-CN", L"简体中文"},
        {L"en", L"English"},
        {L"ja", L"日本語"},
        {L"ko", L"한국어"},
        {L"de", L"Deutsch"},
        {L"fr", L"Français"},
        {L"es", L"Español"},
        {L"it", L"Italiano"},
        {L"pt", L"Português"},
        {L"ru", L"Русский"},
    };
    return list;
}

int detectSystemIndex() {
    wchar_t locale[LOCALE_NAME_MAX_LENGTH]{};
    if (GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH) > 0) {
        std::wstring name(locale);
        if (name.rfind(L"zh", 0) == 0) return 0;
        if (name.rfind(L"ja", 0) == 0) return 2;
        if (name.rfind(L"ko", 0) == 0) return 3;
        if (name.rfind(L"de", 0) == 0) return 4;
        if (name.rfind(L"fr", 0) == 0) return 5;
        if (name.rfind(L"es", 0) == 0) return 6;
        if (name.rfind(L"it", 0) == 0) return 7;
        if (name.rfind(L"pt", 0) == 0) return 8;
        if (name.rfind(L"ru", 0) == 0) return 9;
        return 1;
    }
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
        case LANG_CHINESE: return 0;
        case LANG_JAPANESE: return 2;
        case LANG_KOREAN: return 3;
        case LANG_GERMAN: return 4;
        case LANG_FRENCH: return 5;
        case LANG_SPANISH: return 6;
        case LANG_ITALIAN: return 7;
        case LANG_PORTUGUESE: return 8;
        case LANG_RUSSIAN: return 9;
        default: return 1;
    }
}

int codeIndex(const std::wstring& code) {
    const auto& list = options();
    for (size_t i = 0; i < list.size(); ++i)
        if (code == list[i].code) return int(i);
    return 1;
}

std::atomic<int>& activeSlot() {
    static std::atomic<int> slot{detectSystemIndex()};
    return slot;
}

std::wstring& settingSlot() {
    static std::wstring value = L"system";
    return value;
}

} // namespace

const std::vector<LanguageOption>& languageOptions() { return options(); }

bool isValidSetting(const std::wstring& setting) {
    if (setting == L"system") return true;
    for (const auto& option : options())
        if (setting == option.code) return true;
    return false;
}

std::wstring normalizeSetting(const std::wstring& setting) {
    return isValidSetting(setting) ? setting : L"system";
}

void setLanguage(const std::wstring& setting) {
    std::wstring normalized = normalizeSetting(setting);
    int index = normalized == L"system" ? detectSystemIndex() : codeIndex(normalized);
    settingSlot() = normalized;
    activeSlot().store(index, std::memory_order_release);
}

const std::wstring& languageSetting() { return settingSlot(); }

std::wstring effectiveLanguage() {
    return options()[size_t(activeSlot().load(std::memory_order_acquire))].code;
}

const wchar_t* displayName(const std::wstring& setting) {
    const auto& list = options();
    if (setting == L"system") {
        int index = activeSlot().load(std::memory_order_acquire);
        if (index >= 0 && index < int(list.size())) return list[size_t(index)].name;
        return list[1].name;
    }
    for (const auto& option : list)
        if (setting == option.code) return option.name;
    return list[1].name;
}

const wchar_t* tr(const wchar_t* source) {
    if (!source) return L"";
    int index = activeSlot().load(std::memory_order_acquire);
    if (index <= 0 || index > 9) return source;
    const auto& map = indexMap();
    auto it = map.find(std::wstring_view(source));
    if (it == map.end()) return source;
    const wchar_t* text = it->second->text[index - 1];
    return (text && *text) ? text : source;
}

std::wstring tf(const wchar_t* sourceTemplate, std::initializer_list<std::wstring> args) {
    std::wstring result(tr(sourceTemplate));
    int i = 0;
    for (const std::wstring& arg : args) {
        std::wstring token = L"{" + std::to_wstring(i++) + L"}";
        size_t pos = 0;
        while ((pos = result.find(token, pos)) != std::wstring::npos) {
            result.replace(pos, token.size(), arg);
            pos += arg.size();
        }
    }
    return result;
}

} // namespace i18n
} // namespace ac3
