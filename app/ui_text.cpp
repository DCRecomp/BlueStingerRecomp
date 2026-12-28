#include "ui_text.h"

#include <mutex>
#include <set>
#include <unordered_map>

namespace bs {
namespace {

// ingles (a chave), espanhol, frances, russo, japones, chines simplificado. Mudou um texto japones ou chines? Rode
// tools/dev/fontes_cjk.py: a fonte embutida so tem os caracteres usados aqui (o teste remaster_desenho acusa os que faltam).
struct Row {
    const char *en, *es, *fr, *ru, *ja, *zh;
};
constexpr Row kRows[] = {
    {"on", "activado", "activé", "вкл.", "オン", "开"},
    {"off", "desactivado", "désactivé", "выкл.", "オフ", "关"},
    {" (coming soon)", " (próximamente)", " (bientôt)", " (скоро)", "（近日対応）", "（即将推出）"},
    {" (Vulkan only)", " (solo con Vulkan)", " (Vulkan uniquement)", " (только Vulkan)", "（Vulkanのみ）", "（仅限 Vulkan）"},
    {"Free Camera", "Cámara libre", "Caméra libre", "Свободная камера", "フリーカメラ", "自由视角"},
    {"Back", "Volver", "Retour", "Назад", "戻る", "返回"},
    {"Graphics", "Gráficos", "Graphismes", "Графика", "グラフィック", "图像"},
    {"Audio", "Audio", "Audio", "Звук", "オーディオ", "音频"},
    {"Subtitles", "Subtítulos", "Sous-titres", "Субтитры", "字幕", "字幕"},
    {"Controls", "Controles", "Commandes", "Управление", "操作設定", "控制"},
    {"Restore defaults", "Restaurar valores predeterminados", "Rétablir les réglages par défaut", "Сбросить настройки", "初期設定に戻す", "恢复默认设置"},
    {"Return to game", "Volver al juego", "Retour au jeu", "Вернуться в игру", "ゲームに戻る", "返回游戏"},
    {"Quit game", "Salir del juego", "Quitter le jeu", "Выйти из игры", "ゲームを終了", "退出游戏"},
    {"windowed", "ventana", "fenêtre", "в окне", "ウィンドウ", "窗口"},
    {"fullscreen", "pantalla completa", "plein écran", "полный экран", "フルスクリーン", "全屏"},
    {"borderless", "sin bordes", "sans bordures", "без рамки", "ボーダーレス", "无边框"},
    {"anisotropic", "anisotrópico", "anisotrope", "анизотропная", "異方性", "各向异性"},
    {"Renderer", "Renderizador", "Moteur de rendu", "Рендерер", "レンダラー", "渲染器"},
    {"software (CPU, slower)", "software (CPU, más lento)", "logiciel (CPU, plus lent)", "программный (ЦП, медленнее)", "ソフトウェア（CPU、低速）", "软件（CPU，较慢）"},
    {" (16:9: using ", " (16:9: en uso ", " (16:9 : utilisé ", " (16:9: сейчас ", " (16:9: 使用中 ", " (16:9：当前 "},
    {"Internal resolution", "Resolución interna", "Résolution interne", "Внутреннее разрешение", "内部解像度", "内部分辨率"},
    {"Render scale", "Escala de renderizado", "Échelle de rendu", "Масштаб рендеринга", "レンダースケール", "渲染比例"},
    {"4:3 (original)", "4:3 (original)", "4:3 (original)", "4:3 (оригинал)", "4:3（オリジナル）", "4:3（原版）"},
    {" (16:9 Vulkan only)", " (16:9 solo con Vulkan)", " (16:9 : Vulkan uniquement)", " (16:9 только с Vulkan)", "（16:9はVulkanのみ）", "（16:9 仅限 Vulkan）"},
    {" (16:9 unavailable)", " (16:9 no disponible)", " (16:9 indisponible)", " (16:9 недоступно)", "（16:9は使用不可）", "（16:9 不可用）"},
    {"Aspect ratio", "Relación de aspecto", "Format d'image", "Соотношение сторон", "アスペクト比", "画面比例"},
    {"Display mode", "Modo de pantalla", "Mode d'affichage", "Режим экрана", "表示モード", "显示模式"},
    {"default", "predeterminado", "par défaut", "по умолчанию", "標準", "默认"},
    {"Window size", "Tamaño de la ventana", "Taille de la fenêtre", "Размер окна", "ウィンドウサイズ", "窗口大小"},
    {"Texture filtering", "Filtrado de texturas", "Filtrage des textures", "Фильтрация текстур", "テクスチャフィルタリング", "纹理过滤"},
    {"Antialiasing", "Antialiasing", "Anticrénelage", "Сглаживание", "アンチエイリアス", "抗锯齿"},
    {"area downscale", "reducción por área", "réduction par zone", "уменьшение по площади", "面積縮小", "区域缩小"},
    {"area and edges", "área y bordes", "zone et contours", "площадь и края", "面積とエッジ", "区域与边缘"},
    {"Shadows", "Sombras", "Ombres", "Тени", "影", "阴影"},
    {"enhanced", "calidad mejorada", "qualité améliorée", "улучшенное качество", "強化", "增强"},
    {"Enhanced lighting", "Iluminación mejorada", "Éclairage amélioré", "Улучшенное освещение", "強化ライティング", "增强光照"},
    {"high", "alta", "élevée", "высокое", "高", "高"},
    {"Water", "Agua", "Eau", "Вода", "水", "水面"},
    {"HD textures", "Texturas HD", "Textures HD", "HD-текстуры", "HDテクスチャ", "高清纹理"},
    {"Movies", "Vídeos", "Vidéos", "Видеоролики", "ムービー", "影片"},
    {"original", "original", "original", "оригинал", "オリジナル", "原版"},
    {"original (640x480)", "original (640x480)", "original (640x480)", "оригинал (640x480)", "オリジナル (640x480)", "原版 (640x480)"},
    {"originals", "originales", "originales", "оригинальные", "オリジナル", "原版"},
    {"Image effects", "Efectos de imagen", "Effets d'image", "Эффекты изображения", "画像エフェクト", "画面效果"},
    {"Light graphics (more speed)", "Gráficos ligeros (más velocidad)", "Graphismes légers (plus rapide)", "Лёгкая графика (быстрее)", "軽量グラフィック（高速）", "轻量画质（更流畅）"},
    {"Color correction", "Corrección de color", "Correction des couleurs", "Цветокоррекция", "色補正", "色彩校正"},
    {"Brightness", "Brillo", "Luminosité", "Яркость", "明るさ", "亮度"},
    {"Contrast", "Contraste", "Contraste", "Контраст", "コントラスト", "对比度"},
    {"Saturation", "Saturación", "Saturation", "Насыщенность", "彩度", "饱和度"},
    {"  Exposure (EV)", "  Exposición (EV)", "  Exposition (EV)", "  Экспозиция (EV)", "  露出 (EV)", "  曝光 (EV)"},
    {"  Highlights", "  Luces altas", "  Hautes lumières", "  Света", "  ハイライト", "  高光"},
    {"  Shadows", "  Sombras", "  Ombres", "  Тени", "  シャドウ", "  暗部"},
    {"Sharpening", "Nitidez", "Netteté", "Резкость", "シャープネス", "锐化"},
    {"  Threshold", "  Umbral", "  Seuil", "  Порог", "  しきい値", "  阈值"},
    {"  Radius", "  Radio", "  Rayon", "  Радиус", "  半径", "  半径"},
    {"  Strength", "  Intensidad", "  Intensité", "  Сила", "  強さ", "  强度"},
    {"low", "baja", "basse", "низкое", "低", "低"},
    {"medium", "media", "moyenne", "среднее", "中", "中"},
    {"  Quality", "  Calidad", "  Qualité", "  Качество", "  品質", "  质量"},
    {"CRT filter", "Filtro CRT", "Filtre CRT", "Фильтр ЭЛТ", "CRTフィルター", "CRT 滤镜"},
    {"requires 1080p internal resolution or higher", "requiere resolución interna de 1080p o más", "nécessite une résolution interne de 1080p ou plus", "нужно внутреннее разрешение от 1080p", "内部解像度1080p以上が必要", "需要 1080p 或更高的内部分辨率"},
    {"  Scanlines", "  Líneas de barrido", "  Lignes de balayage", "  Строки развёртки", "  走査線", "  扫描线"},
    {"  Mask", "  Máscara", "  Masque", "  Маска", "  マスク", "  荫罩"},
    {"  Vignette", "  Viñeta", "  Vignettage", "  Виньетка", "  ビネット", "  暗角"},
    {"Mod shader", "Shader de mod", "Shader de mod", "Шейдер из мода", "MODシェーダー", "模组着色器"},
    {"none", "ninguno", "aucun", "нет", "なし", "无"},
    {"Invalid shaders", "Shaders no válidos", "Shaders non valides", "Неверные шейдеры", "無効なシェーダー", "无效着色器"},
    {" (disabled; see the log)", " (desactivados; ver el registro)", " (désactivés ; voir le journal)", " (отключены; см. журнал)", "（無効化済み、ログ参照）", "（已禁用，见日志）"},
    {"Master volume", "Volumen general", "Volume général", "Общая громкость", "全体の音量", "主音量"},
    {"Music", "Música", "Musique", "Музыка", "音楽", "音乐"},
    {"Effects", "Efectos", "Effets", "Эффекты", "効果音", "音效"},
    {"Voices", "Voces", "Voix", "Голоса", "音声", "语音"},
    {"Language", "Idioma", "Langue", "Язык", "言語", "语言"},
    {"Disabled", "Desactivados", "Désactivés", "Отключены", "無効", "已关闭"},
    {"Text size", "Tamaño del texto", "Taille du texte", "Размер текста", "文字サイズ", "文字大小"},
    {"Outline", "Contorno", "Contour", "Контур", "縁取り", "描边"},
    {"Background", "Fondo", "Fond", "Фон", "背景", "背景"},
    {"Speaker names", "Nombre del personaje", "Nom du personnage", "Имена говорящих", "話者名", "说话者姓名"},
    {"unavailable", "no disponible", "indisponible", "недоступно", "使用不可", "不可用"},
    {"Camera", "Cámara", "Caméra", "Камера", "カメラ", "视角"},
    {"error in controles.toml", "error en controles.toml", "erreur dans controles.toml", "ошибка в controles.toml", "controles.tomlにエラー", "controles.toml 有错误"},
    {"set by --map", "definido por --map", "défini par --map", "задано через --map", "--mapで設定済み", "由 --map 设定"},
    {"unavailable with XInput", "no disponible con XInput", "indisponible avec XInput", "недоступно с XInput", "XInputでは使用不可", "XInput 下不可用"},
    {"Keyboard", "Teclado", "Clavier", "Клавиатура", "キーボード", "键盘"},
    {"Gamepad", "Mando", "Manette", "Геймпад", "ゲームパッド", "手柄"},
    {"Restore controls", "Restaurar controles", "Rétablir les commandes", "Сбросить управление", "操作設定を初期化", "恢复默认控制"},
    {"Analog sticks", "Palancas analógicas", "Sticks analogiques", "Аналоговые стики", "アナログスティック", "模拟摇杆"},
    {"left moves", "izquierda mueve", "gauche : marcher", "левый: ходьба", "左で移動", "左摇杆移动"},
    {"right moves", "derecha mueve", "droit : marcher", "правый: ходьба", "右で移動", "右摇杆移动"},
    {"custom", "personalizado", "personnalisé", "свои", "カスタム", "自定义"},
    {"Mode", "Modo", "Mode", "Режим", "モード", "模式"},
    {"Movement", "Movimiento", "Déplacement", "Движение", "移動", "移动"},
    {"Camera-relative", "Relativo a la cámara", "Relatif à la caméra", "Относительно камеры", "カメラ基準", "相对视角"},
    {"Horizontal sensitivity", "Sensibilidad horizontal", "Sensibilité horizontale", "Чувствительность по горизонтали", "左右の感度", "水平灵敏度"},
    {"Vertical sensitivity", "Sensibilidad vertical", "Sensibilité verticale", "Чувствительность по вертикали", "上下の感度", "垂直灵敏度"},
    {"Dead zone", "Zona muerta", "Zone morte", "Мёртвая зона", "デッドゾーン", "死区"},
    {"Invert Y axis", "Invertir eje Y", "Inverser l'axe Y", "Инвертировать ось Y", "Y軸反転", "反转 Y 轴"},
    {"Smoothing", "Suavizado", "Lissage", "Сглаживание", "スムージング", "平滑"},
    {"Recenter with R3", "Centrar con R3", "Recentrer avec R3", "Центрировать по R3", "R3で中央に戻す", "R3 回正视角"},
    {"Upward limit", "Límite hacia arriba", "Limite vers le haut", "Предел вверх", "上方向の限界", "向上限制"},
    {"Downward limit", "Límite hacia abajo", "Limite vers le bas", "Предел вниз", "下方向の限界", "向下限制"},
    {"Settings", "Configuración", "Paramètres", "Настройки", "設定", "设置"},
    {"Arrows / D-pad: navigate     ◀ ▶: change     Enter / A: select     Esc / B: back", "Flechas / cruceta: navegar     ◀ ▶: cambiar     Enter / A: elegir     Esc / B: volver", "Flèches / croix : naviguer     ◀ ▶ : modifier     Entrée / A : choisir     Échap / B : retour", "Стрелки / крестовина: выбор     ◀ ▶: изменить     Enter / A: принять     Esc / B: назад", "矢印 / 十字キー: 選択     ◀ ▶: 変更     Enter / A: 決定     Esc / B: 戻る", "方向键 / 十字键：选择     ◀ ▶：更改     Enter / A：确定     Esc / B：返回"},
    {"Keep this display setting? It reverts automatically in {0} s. (Enter/A = keep, Esc/B = undo)", "¿Mantener esta configuración de pantalla? Se revierte sola en {0} s. (Enter/A = mantener, Esc/B = deshacer)", "Conserver ce réglage d'affichage ? Il sera annulé dans {0} s. (Entrée/A = conserver, Échap/B = annuler)", "Оставить эти настройки экрана? Они вернутся сами через {0} с. (Enter/A = оставить, Esc/B = отменить)", "この表示設定を維持しますか？{0}秒後に自動で元に戻ります。（Enter/A = 維持、Esc/B = 元に戻す）", "保留此显示设置吗？{0} 秒后将自动还原。（Enter/A = 保留，Esc/B = 撤销）"},
    {"Restore all default settings? (Enter/A = yes, Esc/B = no)", "¿Restaurar toda la configuración predeterminada? (Enter/A = sí, Esc/B = no)", "Rétablir tous les réglages par défaut ? (Entrée/A = oui, Échap/B = non)", "Сбросить все настройки? (Enter/A = да, Esc/B = нет)", "すべての設定を初期状態に戻しますか？（Enter/A = はい、Esc/B = いいえ）", "恢复所有默认设置吗？（Enter/A = 是，Esc/B = 否）"},
    {"Restore the default controls? (Enter/A = yes, Esc/B = no)", "¿Restaurar los controles predeterminados? (Enter/A = sí, Esc/B = no)", "Rétablir les commandes par défaut ? (Entrée/A = oui, Échap/B = non)", "Сбросить управление? (Enter/A = да, Esc/B = нет)", "操作設定を初期状態に戻しますか？（Enter/A = はい、Esc/B = いいえ）", "恢复默认控制吗？（Enter/A = 是，Esc/B = 否）"},
    {"Quit the game? Unsaved progress will be lost. (Enter/A = quit, Esc/B = stay)", "¿Salir del juego? Se perderá lo que no se haya guardado. (Enter/A = salir, Esc/B = seguir)", "Quitter le jeu ? La progression non sauvegardée sera perdue. (Entrée/A = quitter, Échap/B = rester)", "Выйти из игры? Несохранённый прогресс будет потерян. (Enter/A = выйти, Esc/B = остаться)", "ゲームを終了しますか？セーブしていない進行は失われます。（Enter/A = 終了、Esc/B = 続ける）", "退出游戏吗？未保存的进度将会丢失。（Enter/A = 退出，Esc/B = 留下）"},
    {"Press the new button for \"{0}\". {1} s (Esc = cancel)", "Pulsa el nuevo botón para \"{0}\". {1} s (Esc = cancelar)", "Appuyez sur le nouveau bouton pour « {0} ». {1} s (Échap = annuler)", "Нажмите новую кнопку для «{0}». {1} с (Esc = отмена)", "「{0}」の新しいボタンを押してください。{1}秒（Esc = キャンセル）", "请按下“{0}”的新按钮。{1} 秒（Esc = 取消）"},
    {"Press the new key for \"{0}\". {1} s (Esc = cancel)", "Pulsa la nueva tecla para \"{0}\". {1} s (Esc = cancelar)", "Appuyez sur la nouvelle touche pour « {0} ». {1} s (Échap = annuler)", "Нажмите новую клавишу для «{0}». {1} с (Esc = отмена)", "「{0}」の新しいキーを押してください。{1}秒（Esc = キャンセル）", "请按下“{0}”的新按键。{1} 秒（Esc = 取消）"},
    {"D-pad up", "Cruceta: arriba", "Croix : haut", "Крестовина: вверх", "十字キー 上", "十字键上"},
    {"D-pad down", "Cruceta: abajo", "Croix : bas", "Крестовина: вниз", "十字キー 下", "十字键下"},
    {"D-pad left", "Cruceta: izquierda", "Croix : gauche", "Крестовина: влево", "十字キー 左", "十字键左"},
    {"D-pad right", "Cruceta: derecha", "Croix : droite", "Крестовина: вправо", "十字キー 右", "十字键右"},
    {"Left trigger", "Gatillo izquierdo", "Gâchette gauche", "Левый триггер", "左トリガー", "左扳机"},
    {"Right trigger", "Gatillo derecho", "Gâchette droite", "Правый триггер", "右トリガー", "右扳机"},
    {"Move up", "Andar: arriba", "Marcher : haut", "Идти: вверх", "移動 上", "向上移动"},
    {"Move down", "Andar: abajo", "Marcher : bas", "Идти: вниз", "移動 下", "向下移动"},
    {"Move left", "Andar: izquierda", "Marcher : gauche", "Идти: влево", "移動 左", "向左移动"},
    {"Move right", "Andar: derecha", "Marcher : droite", "Идти: вправо", "移動 右", "向右移动"},
    {"Recenter camera", "Centrar la cámara", "Recentrer la caméra", "Центрировать камеру", "カメラを中央に戻す", "回正视角"},
    {"Up arrow", "Flecha arriba", "Flèche haut", "Стрелка вверх", "上矢印", "上方向键"},
    {"Down arrow", "Flecha abajo", "Flèche bas", "Стрелка вниз", "下矢印", "下方向键"},
    {"Left arrow", "Flecha izquierda", "Flèche gauche", "Стрелка влево", "左矢印", "左方向键"},
    {"Right arrow", "Flecha derecha", "Flèche droite", "Стрелка вправо", "右矢印", "右方向键"},
    {"Space", "Espacio", "Espace", "Пробел", "スペース", "空格"},
    {"The controls could not be saved. Nothing changed. (Enter/A = continue)", "No se pudieron guardar los controles. No cambió nada. (Enter/A = continuar)", "Impossible d'enregistrer les commandes. Rien n'a changé. (Entrée/A = continuer)", "Не удалось сохранить управление. Ничего не изменилось. (Enter/A = продолжить)", "操作設定を保存できませんでした。変更はありません。（Enter/A = 続ける）", "无法保存控制设置，未作任何更改。（Enter/A = 继续）"},
    {"date unknown", "fecha desconocida", "date inconnue", "дата неизвестна", "日付不明", "日期未知"},
    {"Profile {0}", "Perfil {0}", "Profil {0}", "Профиль {0}", "プロファイル {0}", "存档 {0}"},
    {"New game", "Nueva partida", "Nouvelle partie", "Новая игра", "ニューゲーム", "新游戏"},
    {"Continue", "Continuar", "Continuer", "Продолжить", "続きから", "继续"},
    {"No saved profile", "Ningún perfil guardado", "Aucun profil sauvegardé", "Нет сохранений", "セーブデータなし", "没有存档"},
    {"Load", "Cargar", "Charger", "Загрузить", "ロード", "读取"},
    {"Extras", "Extras", "Bonus", "Дополнительно", "エクストラ", "附加内容"},
    {"Quit", "Salir", "Quitter", "Выход", "終了", "退出"},
    {"Resume", "Continuar", "Reprendre", "Продолжить", "再開", "继续"},
    {"Save", "Guardar", "Sauvegarder", "Сохранить", "セーブ", "保存"},
    {"At the game's save points", "En los puntos de guardado del juego", "Aux points de sauvegarde du jeu", "В точках сохранения игры", "ゲーム内のセーブポイントで", "在游戏的存档点保存"},
    {"Main menu", "Menú principal", "Menu principal", "Главное меню", "メインメニュー", "主菜单"},
    {"Damaged file", "Archivo dañado", "Fichier endommagé", "Файл повреждён", "ファイル破損", "文件已损坏"},
    {"Empty", "Vacío", "Vide", "Пусто", "空き", "空"},
    {"Cancel", "Cancelar", "Annuler", "Отмена", "キャンセル", "取消"},
    {"Yes, save", "Sí, guardar", "Oui, sauvegarder", "Да, сохранить", "はい、セーブする", "是，保存"},
    {"Yes, continue", "Sí, continuar", "Oui, continuer", "Да, продолжить", "はい、続ける", "是，继续"},
    {"Load this profile? Progress since the last save will be lost.", "¿Cargar este perfil? Se perderá el progreso desde el último guardado.", "Charger ce profil ? La progression depuis la dernière sauvegarde sera perdue.", "Загрузить этот профиль? Прогресс после последнего сохранения будет потерян.", "このプロファイルをロードしますか？最後のセーブ以降の進行は失われます。", "读取此存档吗？上次保存之后的进度将会丢失。"},
    {"Return to the main menu? Progress since the last save will be lost.", "¿Volver al menú principal? Se perderá el progreso desde el último guardado.", "Revenir au menu principal ? La progression depuis la dernière sauvegarde sera perdue.", "Вернуться в главное меню? Прогресс после последнего сохранения будет потерян.", "メインメニューに戻りますか？最後のセーブ以降の進行は失われます。", "返回主菜单吗？上次保存之后的进度将会丢失。"},
    {"Quit the game? Progress since the last save will be lost.", "¿Salir del juego? Se perderá el progreso desde el último guardado.", "Quitter le jeu ? La progression depuis la dernière sauvegarde sera perdue.", "Выйти из игры? Прогресс после последнего сохранения будет потерян.", "ゲームを終了しますか？最後のセーブ以降の進行は失われます。", "退出游戏吗？上次保存之后的进度将会丢失。"},
    {"Overwrite Profile {0}? The save in it will be replaced.", "¿Sobrescribir el perfil {0}? Se reemplazará la partida guardada en él.", "Écraser le profil {0} ? Sa sauvegarde sera remplacée.", "Перезаписать профиль {0}? Его сохранение будет заменено.", "プロファイル {0} に上書きしますか？元のセーブデータは置き換えられます。", "覆盖存档 {0} 吗？其中的内容将被替换。"},
    {"Enter or A: select   ·   Esc or B: back", "Enter o A: elegir   ·   Esc o B: volver", "Entrée ou A : choisir   ·   Échap ou B : retour", "Enter или A: принять   ·   Esc или B: назад", "Enter / A: 決定   ·   Esc / B: 戻る", "Enter / A：确定   ·   Esc / B：返回"},
    {"Enter or A: select", "Enter o A: elegir", "Entrée ou A : choisir", "Enter или A: принять", "Enter / A: 決定", "Enter / A：确定"},
    {"Paused", "Pausa", "Pause", "Пауза", "ポーズ", "暂停"},
    {"Enter or A: select   ·   Esc or B: resume", "Enter o A: elegir   ·   Esc o B: continuar", "Entrée ou A : choisir   ·   Échap ou B : reprendre", "Enter или A: принять   ·   Esc или B: продолжить", "Enter / A: 決定   ·   Esc / B: 再開", "Enter / A：确定   ·   Esc / B：继续"},
    {"Choose a profile", "Elige un perfil", "Choisissez un profil", "Выберите профиль", "プロファイルを選んでください", "选择存档"},
    {"Choose where to save", "Elige dónde guardar", "Choisissez où sauvegarder", "Выберите, куда сохранить", "セーブ先を選んでください", "选择保存位置"},
    {"Enter or A: save   ·   Esc or B: cancel", "Enter o A: guardar   ·   Esc o B: cancelar", "Entrée ou A : sauvegarder   ·   Échap ou B : annuler", "Enter или A: сохранить   ·   Esc или B: отмена", "Enter / A: セーブ   ·   Esc / B: キャンセル", "Enter / A：保存   ·   Esc / B：取消"},
    {"Confirm", "Confirmar", "Confirmer", "Подтверждение", "確認", "确认"},
    {"Blue Stinger Recompiled: an open-source community project (MIT). The game comes from the player's own disc; nothing from it is distributed by the project. Blue Stinger is a trademark of its owner.", "Blue Stinger Recompiled: proyecto comunitario de código abierto (MIT). El juego sale del disco del propio jugador; el proyecto no distribuye nada de él. Blue Stinger es una marca de su titular.", "Blue Stinger Recompiled : projet communautaire open source (MIT). Le jeu provient du disque du joueur ; le projet n'en distribue rien. Blue Stinger est une marque de son propriétaire.", "Blue Stinger Recompiled: проект сообщества с открытым кодом (MIT). Игра берётся с собственного диска игрока; проект не распространяет её данные. Blue Stinger является товарным знаком своего владельца.", "Blue Stinger Recompiled: オープンソースのコミュニティプロジェクトです（MIT）。ゲームはプレイヤー自身のディスクから読み込まれ、ゲームのデータは一切配布していません。Blue Stingerは権利者の商標です。", "Blue Stinger Recompiled：开源社区项目（MIT）。游戏来自玩家自己的光盘，本项目不分发其中的任何内容。Blue Stinger 是其所有者的商标。"},
    {"Version ", "Versión ", "Version ", "Версия ", "バージョン ", "版本 "},
    {"Please wait", "Espera", "Veuillez patienter", "Подождите", "お待ちください", "请稍候"},
    {"Something went wrong", "Algo salió mal", "Un problème est survenu", "Что-то пошло не так", "問題が発生しました", "出现问题"},
    {"This profile could not be loaded. The file may be damaged or not belong to this game.", "No se pudo cargar este perfil. El archivo puede estar dañado o no ser de este juego.", "Impossible de charger ce profil. Le fichier est peut-être endommagé ou n'appartient pas à ce jeu.", "Не удалось загрузить профиль. Возможно, файл повреждён или не от этой игры.", "このプロファイルをロードできませんでした。ファイルが壊れているか、このゲームのものではない可能性があります。", "无法读取此存档。文件可能已损坏，或不属于本游戏。"},
    {"The game did not finish saving.", "El juego no terminó de guardar.", "Le jeu n'a pas terminé la sauvegarde.", "Игра не завершила сохранение.", "セーブが完了しませんでした。", "游戏未能完成保存。"},
    {"Game saved to profile {0}.", "Partida guardada en el perfil {0}.", "Partie sauvegardée dans le profil {0}.", "Игра сохранена в профиль {0}.", "プロファイル {0} にセーブしました。", "已保存到存档 {0}。"},
    {"The game could not be saved. Check the free disk space and try again at the save point.", "No se pudo guardar. Comprueba el espacio libre en disco e inténtalo de nuevo en el punto de guardado.", "Impossible de sauvegarder. Vérifiez l'espace disque et réessayez au point de sauvegarde.", "Не удалось сохранить. Проверьте свободное место на диске и повторите попытку в точке сохранения.", "セーブできませんでした。ディスクの空き容量を確認し、セーブポイントでもう一度お試しください。", "无法保存。请检查磁盘可用空间，然后在存档点重试。"},
    {"Loading profile {0}...", "Cargando el perfil {0}...", "Chargement du profil {0}...", "Загрузка профиля {0}...", "プロファイル {0} をロード中...", "正在读取存档 {0}..."},
    {"Saving to profile {0}...", "Guardando en el perfil {0}...", "Sauvegarde dans le profil {0}...", "Сохранение в профиль {0}...", "プロファイル {0} にセーブ中...", "正在保存到存档 {0}..."},
    {"Record a problem", "Grabar un problema", "Enregistrer un problème", "Записать проблему", "問題を記録", "录制问题"},
    {"Stop and save recording", "Detener y guardar la grabación", "Arrêter et sauvegarder", "Остановить и сохранить", "記録を停止して保存", "停止并保存录制"},
    {"Record a problem: hold LB + RB", "Grabar un problema: mantener LB + RB", "Enregistrer un problème : LB + RB", "Запись проблемы: удерживать LB + RB", "問題を記録: LB + RB長押し", "录制问题：按住 LB + RB"},
    {"LB/RB used in game", "LB/RB en uso en el juego", "LB/RB utilisés en jeu", "LB/RB заняты в игре", "LB/RBはゲームで使用中", "LB/RB 已在游戏中使用"},
    {"Recording the problem. To stop and save, hold LB + RB or use the menu.", "Grabando el problema. Para detener y guardar, mantén LB + RB o usa el menú.", "Enregistrement du problème. Pour arrêter et sauvegarder, maintenez LB + RB ou utilisez le menu.", "Идёт запись проблемы. Чтобы остановить и сохранить, удерживайте LB + RB или откройте меню.", "問題を記録中です。停止して保存するには、LB + RBを長押しするかメニューを使ってください。", "正在录制问题。要停止并保存，请按住 LB + RB 或使用菜单。"},
    {"Recording the problem. To stop and save, use the menu.", "Grabando el problema. Para detener y guardar, usa el menú.", "Enregistrement du problème. Pour arrêter et sauvegarder, utilisez le menu.", "Идёт запись проблемы. Чтобы остановить и сохранить, откройте меню.", "問題を記録中です。停止して保存するには、メニューを使ってください。", "正在录制问题。要停止并保存，请使用菜单。"},
    {"Recording saved in the game's bugs folder:\n", "Grabación guardada en la carpeta bugs del juego:\n", "Enregistrement placé dans le dossier bugs du jeu :\n", "Запись сохранена в папке bugs игры:\n", "ゲームのbugsフォルダーに保存しました:\n", "录制内容已保存到游戏的 bugs 文件夹：\n"},
    {"Could not save. The recording is still running.", "No se pudo guardar. La grabación continúa.", "Impossible de sauvegarder. L'enregistrement continue.", "Не удалось сохранить. Запись продолжается.", "保存できませんでした。記録は続いています。", "无法保存。录制仍在继续。"},
    {"Could not save the recording.", "No se pudo guardar la grabación.", "Impossible de sauvegarder l'enregistrement.", "Не удалось сохранить запись.", "記録を保存できませんでした。", "无法保存录制内容。"},
    {"Describe the problem", "Describe el problema", "Décrivez le problème", "Опишите проблему", "問題の説明", "描述问题"},
    {"Describe what happened and where. Enter saves. Esc cancels.", "Describe qué pasó y dónde. Enter guarda. Esc cancela.", "Décrivez ce qui s'est passé et où. Entrée enregistre. Échap annule.", "Опишите, что случилось и где. Enter сохраняет. Esc отменяет.", "何がどこで起きたかを書いてください。Enterで保存、Escでキャンセルします。", "请描述发生了什么以及在哪里。Enter 保存，Esc 取消。"},
    {"The data stays on this computer.", "Los datos se quedan en este ordenador.", "Les données restent sur cet ordinateur.", "Данные остаются на этом компьютере.", "データはこのコンピューターにだけ残ります。", "数据只保存在这台电脑上。"},
    {"Recording report: F5 ends it", "Grabando informe: F5 termina", "Enregistrement du rapport : F5 pour terminer", "Запись отчёта: F5 завершает", "レポートを記録中: F5で終了", "正在录制报告：按 F5 结束"},
    {"Freeze recorded: ", "Bloqueo registrado: ", "Blocage enregistré : ", "Зависание записано: ", "フリーズを記録しました: ", "已记录卡死："},
    {"Report saved", "Informe guardado", "Rapport enregistré", "Отчёт сохранён", "レポートを保存しました", "报告已保存"},
    {"Send this folder as a ZIP file.", "Envía esta carpeta en un ZIP.", "Envoyez ce dossier dans un fichier ZIP.", "Отправьте эту папку в архиве ZIP.", "このフォルダーをZIPにして送ってください。", "请将此文件夹打包为 ZIP 发送。"},
    {"Could not save the report", "No se pudo guardar el informe", "Impossible d'enregistrer le rapport", "Не удалось сохранить отчёт", "レポートを保存できませんでした", "无法保存报告"},
    {"The game stopped with an error:\n", "El juego se detuvo por un error:\n", "Le jeu s'est arrêté sur une erreur :\n", "Игра остановилась из-за ошибки:\n", "エラーが発生し、ゲームが停止しました:\n", "游戏因错误而停止：\n"},
    {"Video failure:\n", "Fallo de vídeo:\n", "Erreur vidéo :\n", "Ошибка видео:\n", "映像エラー:\n", "视频错误：\n"},
};

const Row* row(std::string_view en) {
    static const std::unordered_map<std::string_view, const Row*> map = [] {
        std::unordered_map<std::string_view, const Row*> m;
        for (const Row& r : kRows) m.emplace(r.en, &r);
        return m;
    }();
    const auto it = map.find(en);
    return it == map.end() ? nullptr : it->second;
}

std::mutex            gMissingLock;
std::set<std::string> gMissing;

} // namespace

UiLang ui_lang(std::string_view b) {
    const std::string_view p = b.substr(0, b.find_first_of("-_"));
    return p == "pt" ? UiLang::Pt : p == "es" ? UiLang::Es : p == "fr" ? UiLang::Fr : p == "ru" ? UiLang::Ru : p == "ja" ? UiLang::Ja
         : p == "zh" ? UiLang::Zh : UiLang::En;
}

const char* ui_lang_code(UiLang l) {
    static constexpr const char* codes[] = {"pt-BR", "en-US", "es-ES", "fr-FR", "ru-RU", "ja-JP", "zh-CN"};
    return codes[size_t(l)];
}

const char* ui_text(UiLang l, const char* pt, const char* en) {
    if (l == UiLang::Pt) return pt;
    if (l == UiLang::En) return en;
    const Row* r = row(en);
    if (!r) {
        if (std::string_view(pt) == en) return en;  // nome igual em todos ("Start", "Backspace")
        const std::lock_guard<std::mutex> g(gMissingLock);
        gMissing.insert(en);
        return en;
    }
    return l == UiLang::Es ? r->es : l == UiLang::Fr ? r->fr : l == UiLang::Ru ? r->ru : l == UiLang::Ja ? r->ja : r->zh;
}

std::string ui_both(UiLang l, const char* pt, const char* en, const char* between) {
    if (l == UiLang::Pt || l == UiLang::En) return std::string(pt) + between + en;
    return ui_text(l, pt, en);
}

std::vector<std::string> ui_keys() {
    std::vector<std::string> k;
    for (const Row& r : kRows) k.push_back(r.en);
    return k;
}

std::vector<std::string> ui_missing() {
    const std::lock_guard<std::mutex> g(gMissingLock);
    return {gMissing.begin(), gMissing.end()};
}

std::string ui_fill(std::string_view model, std::string_view a, std::string_view b) {
    std::string out;
    for (size_t i = 0; i < model.size();) {
        if (model.substr(i, 3) == "{0}") out += a, i += 3;
        else if (model.substr(i, 3) == "{1}") out += b, i += 3;
        else out += model[i++];
    }
    return out;
}

} // namespace bs
