# In-game text in the launcher's language: plan

Status: **partly built.** Written against `main` at d687f08, before any of it existed. Since then:

- Done: the Esc menu (phase 0), the game's own language following the launcher's picker (phase 1), and the Practice
  menu, chat and lobby text (part of phase 2).
- Left: the rest of phase 1 and of phase 2 (section 6 lists the overlays), and phases 3 to 6. Check the code before
  relying on sections 1 to 4, which describe the starting point.

The launcher already speaks eight languages besides English (`es`, `pt-BR`, `fr`, `de`, `ru`, `ja`, `zh-Hans`, `ko`)
and the F1 settings follow it (`lang/pc-settings/<code>.txt`, `port/runtime/gx/pc_settings_lang.h`). Everything else
the player reads in the game is still English, or Japanese when the PC setting **Game language** says so. This
document lists where that text comes from, what each source can and cannot do, the words to use in each language,
how the launcher's choice should reach the game, and the work in order.

## 1. Summary

- In-game text comes from seven different places (section 2). Three of them are the port's own and draw with real
  fonts, so they can show all eight languages with the same file-based lookup the F1 settings use. The rest go
  through Melee's own text engine or are pictures.
- **Melee's own engine can only draw 287 characters at runtime**: full-width ASCII, hiragana, katakana and 15
  kanji (decoded from `lbl_8040C8C0` in `sysdolphin/baselib/hsd_3A76.c`). There is no `é`, `ñ`, `ü`, `ç`, `ß`, no
  Cyrillic, no Hangul and almost no Chinese. Any character outside that set is silently dropped. So text the port
  writes into Melee's menus (online pages, ranked, Rogue, Maker, Stage Builder, 20XX menus) cannot be translated
  into most languages until the port adds a glyph cache to that engine (section 4.3).
- **The disc has exactly two languages**: English (`*.usd`) and Japanese (`*.dat`), switched by the game's saved
  language, which the PC setting **Game language** already overrides on both engines (`mu_language_override`,
  `host::game_language_override`). Japanese is therefore cheap and complete today, announcer included. The other
  six languages can only reach Melee's own menus through the optional **Redesigned UI** (which redraws them with
  ImGui), through runtime replacement of the disc's SIS strings, or through texture packs for text baked into
  pictures.
- Recommended order: wire the text that already has translations (the Esc menu), make **Game language** follow
  the launcher, translate the port's own overlays, then the Redesigned UI, then the glyph cache and the port's
  game-side text, and last (optional) Melee's own disc text and textures.

## 2. Where in-game text comes from

| # | Source | Drawn by | Languages possible | Rough size | Effort |
|---|---|---|---|---|---|
| A | Port overlays: Esc menu, Practice menu, training overlay, PhOB menu, arena panel, chat, lab view, replay bar and HUD, net overlay, sign-in, toasts | ImGui, system fonts with CJK merging (`settings_merge_script_font`) | all 9 | ~2,000 literals outside the F1 panel (practice 507, PhOB 407, training 342, arena 163, chat 104 + `hle/chat.cpp` 45, lab 44, replay 33, net/sign-in/toasts ~30) | M per file, L in total |
| B | Redesigned UI (optional, off by default): main menu, VS rules, CSS/SSS, pause, HUD, results, name entry, online cards | ImGui, bundled Barlow fonts (Latin only, merged with system CJK for the body and heading faces) | all 9, once fonts cover Cyrillic and CJK on every face | ~700 strings in `ui_sources/redesigned/*.inl` (tables 254, menus 244, rules 76, results 48, ranked splash 30, HUD 20, pause 16, ...), including fighter, stage and mode names | L |
| C | Port text written into Melee's own text engine (SIS): online pages and lobby, Slippi/Squad CSS, ranked widgets and reveal, HP mode menus, Rogue, Melee Maker, Stage Builder editor and tile hints, 20XX and TE menus, TMCE OSD, controls | `HSD_SisLib_803A6B98` and friends, built-in 287-glyph font | en and kana-only ja today; all 9 after the glyph cache | ~1,800 literals (HP menu 237, Stage Builder editor 210, Rogue 134+74+74+26, Squad CSS 128, Slippi CSS 124, Maker 113+62+52, online pages 73+43, ranked ~120, TMCE 51, 20XX ~100, ...) | XL (glyph cache L, then M per module) |
| D | Melee's own text files on the disc (SIS archives): `SdMenu` (menu descriptions), `SdRst` (results), `SdTrain`, `SdTou` (tournament), `SdMsgBox`, `SdClr`, `SdDec`, `SdProge`, `SdToy` (trophy names and descriptions) | Melee, each file carries the extra glyph textures its own strings need | en and ja (both on the NTSC disc) | menus and results a few hundred lines; trophies ~290 entries of 3-6 lines each | ja: done. others: L for menus/results, XL for trophies |
| E | Text baked into Melee's textures: `READY`, `GO!`, `GAME!`, `TIME!`, `SUDDEN DEATH`, `NO CONTEST`, `SUCCESS`, `FAILURE`, `COMPLETE`, `NEW RECORD!`, menu header plates, fighter name plates on the CSS, stage names on the SSS, results `WINS` | Melee | en and ja (the `.dat` files carry Japanese art) | estimate 40-80 textures; measure with the texture dump | M per language with the existing texture-pack loader, mostly art work |
| F | Port's baked label art: `mu_baked_friends`, `_slippi`, `_slippi_title`, `_tournament`, `_squad`, `_doubles` (`shim/mu_*_label_art.h`, from `tools/bake_online_labels.py`, `bake_doubles_partner_art.py`, `bake_stagebuilder_label.py`) | the game, as IA4 textures | all 9 (re-bake per language) | ~8 labels | S-M |
| G | Not translatable or not ours to translate | | | | |

Section G, what stays as it is:

- **Voices.** The announcer exists in English and Japanese only and already follows **Game language**. Fighter
  voices are the same in both.
- **What players type.** Name tags, connect codes, room names and lobby chat text are shown as typed. The game's
  SIS font cannot draw a tag outside its 287 characters even now; that is unchanged by this plan.
- **Text that leaves the machine.** Quick chat goes over the wire as message numbers, so each side already shows
  it in its own language once translated; anything sent as text (logs, crash reports, YouGame listing names,
  replay metadata) stays English, as `launcher::lang` already does for text that goes to other players.
- **Disc text in languages Nintendo never shipped on NTSC** cannot be read from the player's disc. It has to be
  supplied by us (section 4.4), and that has a licensing question (section 7).

## 3. Proposed words in each language

Principles:

1. Use the series' official localized term when Nintendo has one in that language (Smash Ultimate exists in
   ja, zh-Hans, ko, ru, fr, de, es; no pt-BR). Melee itself has official English and Japanese only.
2. Stay consistent with the words the F1 settings already use (`lang/pc-settings/*.txt`): es *vidas*,
   pt-BR *cenário/fases*, fr *vies*/*stage*, de *Stock*/*Stage*, ru *арена*, zh-Hans *场地*, ko *스톡*/*스테이지*,
   *Unranked* = *Sin clasificar* / *Sem ranking* / *Non classé* / *Ungewertet* / *Без рейтинга* / *ランクなし* /
   *非排位* / *일반전*, and the Esc menu's lines already in those files.
3. Keep community shorthand untranslated where players use it in every language: KO, SD, CPU, P1-P4, Lv.,
   L-cancel, tech, FD, BF.
4. Each language's lines are proposals for a native speaker to review. Those marked † I am least sure match the
   official localization and should be checked first.

### 3.1 Modes and menus

| English | es | pt-BR | fr | de | ru | ja | zh-Hans | ko |
|---|---|---|---|---|---|---|---|---|
| VS. Mode | Modo VS | Modo VS | Mode VS | VS-Modus | Режим VS | 大乱闘 | 大乱斗 | 대난투 |
| Melee (match) | Combate | Combate | Mêlée | Kampf | Бой | 乱闘 | 乱斗 | 난투 |
| Special Melee | Combate especial | Combate especial | Mêlée spéciale | Spezialkampf | Особый бой | スペシャル乱闘 | 特殊乱斗 | 스페셜 난투 |
| Tournament Melee | Torneo | Torneio | Tournoi | Turnier | Турнир | トーナメント | 比赛 | 토너먼트 |
| 1-P Mode | Modo 1 jugador | Modo 1 jogador | Mode 1 joueur | 1-Spieler-Modus | Одиночная игра | 1人用ゲーム | 单人游戏 | 1인용 게임 |
| Classic | Clásico | Clássico | Classique | Klassisch | Классика | シンプル | 经典模式 | 클래식 |
| Adventure | Aventura | Aventura | Aventure | Abenteuer | Приключение | アドベンチャー | 冒险模式 | 어드벤처 |
| All-Star | All-Star | All-Star | All-Star | All-Star | Все звёзды | オールスター | 全明星 | 올스타 |
| Event Match | Eventos | Eventos | Événements | Events | События | イベント戦 | 活动战 | 이벤트전 |
| Training | Entrenamiento | Treino | Entraînement | Training | Тренировка | トレーニング | 训练 | 트레이닝 |
| Stadium | Estadio | Estádio | Stade | Stadion | Стадион | スタジアム | 体育场 | 스타디움 |
| Target Test † | Destrozadianas | Teste de alvos | Cibles | Zielscheiben | Мишени | ターゲットをこわせ!! | 打破标靶 | 타깃 브레이크 |
| Home-Run Contest † | Béisbol Smash | Desafio Home-Run | Home-run Contest | Homerun-Wettbewerb | Хоумран | ホームランコンテスト | 本垒打大赛 | 홈런 콘테스트 |
| Multi-Man Melee † | Combate multitudinario | Multi-Man Melee | Mêlée multi-adversaires | Multi-Mann-Kampf | Бой с толпой | 組み手 | 组手 | 멀티맨 난투 |
| Trophies | Trofeos | Troféus | Trophées | Trophäen | Трофеи | フィギュア | 手办 | 피규어 |
| Options | Opciones | Opções | Options | Optionen | Настройки | オプション | 选项 | 옵션 |
| Data | Datos | Dados | Données | Daten | Данные | データ | 数据 | 데이터 |
| Name Entry | Introducir nombre | Inserir nome | Saisie du nom | Namenseingabe | Ввод имени | 名前入力 | 输入名称 | 이름 입력 |
| Online Play | Juego en línea | Jogo online | Jeu en ligne | Online-Spiel | Сетевая игра | オンライン | 联机对战 | 온라인 |
| Ranked | Clasificatoria | Ranqueada | Classé | Gewertet | Рейтинговая | ランクマッチ | 排位 | 랭크전 |
| Unranked | Sin clasificar | Sem ranking | Non classé | Ungewertet | Без рейтинга | ランクなし | 非排位 | 일반전 |
| Direct | Directo | Direto | Direct | Direkt | Напрямую | ダイレクト | 直连 | 다이렉트 |
| Doubles | Dobles | Duplas | Double | Doppel | Пары | ダブルス | 双打 | 복식 |
| Friends | Amigos | Amigos | Amis | Freunde | Друзья | フレンド | 好友 | 친구 |
| Connect code | Código de conexión | Código de conexão | Code de connexion | Verbindungscode | Код подключения | 接続コード | 连接代码 | 연결 코드 |
| Replay | Repetición | Replay | Replay | Replay | Повтор | リプレイ | 回放 | 리플레이 |

### 3.2 Rules

| English | es | pt-BR | fr | de | ru | ja | zh-Hans | ko |
|---|---|---|---|---|---|---|---|---|
| Rules | Reglas | Regras | Règles | Regeln | Правила | ルール | 规则 | 룰 |
| Stock | Vidas | Vidas | Vies | Stock | Жизни | ストック | 残机 | 스톡 |
| Time | Tiempo | Tempo | Temps | Zeit | Время | タイム | 时间 | 타임 |
| Stamina | Resistencia | Resistência | Endurance | Ausdauer | Выносливость | スタミナ | 体力 | 체력 |
| Coin | Monedas | Moedas | Pièces | Münzen | Монеты | コイン | 金币 | 코인 |
| Bonus | Bonus | Bônus | Bonus | Bonus | Бонусы | ボーナス | 奖励 | 보너스 |
| Time limit | Límite de tiempo | Limite de tempo | Limite de temps | Zeitlimit | Лимит времени | 制限時間 | 时间限制 | 제한 시간 |
| No limit | Sin límite | Sem limite | Illimité | Unbegrenzt | Без лимита | 無制限 | 无限制 | 무제한 |
| Handicap | Hándicap | Handicap | Handicap | Handicap | Гандикап | ハンデ | 让分 | 핸디캡 |
| Damage ratio † | Ratio de daño | Proporção de dano | Taux de dégâts | Schadensquote | Множитель урона | ふっとび率 | 击飞率 | 날아가는 비율 |
| Items | Objetos | Itens | Objets | Items | Предметы | アイテム | 道具 | 아이템 |
| Item switch | Selector de objetos | Seleção de itens | Sélection d'objets | Item-Auswahl | Выбор предметов | アイテムスイッチ | 道具开关 | 아이템 스위치 |
| Item frequency | Frecuencia de objetos | Frequência de itens | Fréquence des objets | Item-Häufigkeit | Частота предметов | アイテム出現率 | 道具出现率 | 아이템 출현율 |
| Very low / Low / Medium / High / Very high | Muy baja / Baja / Media / Alta / Muy alta | Muito baixa / Baixa / Média / Alta / Muito alta | Très basse / Basse / Moyenne / Haute / Très haute | Sehr niedrig / Niedrig / Mittel / Hoch / Sehr hoch | Очень низкая / Низкая / Средняя / Высокая / Очень высокая | とても少ない / 少ない / 普通 / 多い / とても多い | 极少 / 少 / 中 / 多 / 极多 | 매우 적음 / 적음 / 보통 / 많음 / 매우 많음 |
| Stage selection | Selección de escenario | Seleção de cenário | Sélection du stage | Stage-Auswahl | Выбор арены | ステージ選択 | 场地选择 | 스테이지 선택 |
| Random | Aleatorio | Aleatório | Aléatoire | Zufällig | Случайно | ランダム | 随机 | 랜덤 |
| Team / Teams | Equipo / Equipos | Equipe / Equipes | Équipe / Équipes | Team / Teams | Команда / Команды | チーム | 团队 | 팀 |
| Red / Blue / Green team | Equipo rojo / azul / verde | Equipe vermelha / azul / verde | Équipe rouge / bleue / verte | Team Rot / Blau / Grün | Красные / Синие / Зелёные | 赤チーム / 青チーム / 緑チーム | 红队 / 蓝队 / 绿队 | 레드 팀 / 블루 팀 / 그린 팀 |
| Friendly fire | Fuego amigo | Fogo amigo | Tir allié | Eigentreffer | Огонь по своим | チームアタック | 队友伤害 | 팀 공격 |
| Pause | Pausa | Pausa | Pause | Pause | Пауза | ポーズ | 暂停 | 일시정지 |
| Score display | Mostrar puntuación | Mostrar pontuação | Afficher le score | Punkte anzeigen | Показ очков | スコア表示 | 显示分数 | 점수 표시 |
| Giant / Tiny / Invisible / Single-button / Fixed-camera Melee | Combate gigante / mini / invisible / de un botón / cámara fija | Combate gigante / mini / invisível / de um botão / câmera fixa | Mêlée géante / mini / invisible / à un bouton / caméra fixe | Riesen- / Mini- / Unsichtbar- / Ein-Knopf- / Fixkamera-Kampf | Гигантский / Мини / Невидимый / Одна кнопка / Фикс. камера | 巨大化 / ちびっこ / 透明 / シングルボタン / 固定カメラ乱闘 | 巨大 / 迷你 / 隐形 / 单键 / 固定镜头乱斗 | 거대 / 꼬마 / 투명 / 원버튼 / 고정 카메라 난투 |
| Super Sudden Death | Muerte súbita extrema | Morte súbita extrema | Mort subite extrême | Super-Sudden-Death | Суперсмерть | スーパーサドンデス | 超级骤死战 | 슈퍼 서든데스 |

### 3.3 Match, HUD and results

| English | es | pt-BR | fr | de | ru | ja | zh-Hans | ko |
|---|---|---|---|---|---|---|---|---|
| Ready | ¡Listos! | Prontos! | Prêts ? | Bereit? | Готовы? | レディー | 准备 | 레디 |
| GO! | ¡YA! | JÁ! | GO ! | LOS! | ВПЕРЁД! | ゴー! | 开始! | 고! |
| GAME! / GAME SET | ¡FIN! | FIM! | TERMINÉ ! | SPIELENDE! | КОНЕЦ! | ゲームセット | 比赛结束 | 게임 세트 |
| TIME! | ¡TIEMPO! | TEMPO! | TEMPS ! | ZEIT! | ВРЕМЯ! | タイムアップ | 时间到! | 타임 업! |
| Sudden Death | Muerte súbita | Morte súbita | Mort subite | Sudden Death | Внезапная смерть | サドンデス | 骤死战 | 서든데스 |
| No Contest | Sin resultado | Sem resultado | Pas de résultat | Kein Ergebnis | Без результата | ノーコンテスト | 无效比赛 | 노 콘테스트 |
| Paused / P1 paused | Pausa / Pausa de J1 | Pausado / J1 pausou | Pause / Pause J1 | Pause / P1 pausiert | Пауза / Пауза P1 | ポーズ / 1P ポーズ | 暂停 / P1 暂停 | 일시정지 / P1 일시정지 |
| Results | Resultados | Resultados | Résultats | Ergebnisse | Результаты | リザルト | 结果 | 결과 |
| Winner / Wins | Ganador / Gana | Vencedor / Vence | Vainqueur / Gagne | Sieger / Gewinnt | Победитель / Побеждает | 勝者 / の勝ち | 胜者 / 获胜 | 승자 / 승리 |
| KOs | KOs | KOs | KO | KOs | Нокауты | 撃墜数 | 击坠数 | 격추 수 |
| Falls | Caídas | Quedas | Chutes | Stürze | Падения | 落下数 | 坠落数 | 추락 수 |
| SDs (self-destructs) | Autodestrucciones | Autodestruições | Autodestructions | Selbstzerstörungen | Самоуничтожения | 自滅数 | 自灭数 | 자멸 수 |
| Damage given / taken | Daño causado / recibido | Dano causado / recebido | Dégâts infligés / subis | Schaden ausgeteilt / erlitten | Урон нанесён / получен | 与えたダメージ / 受けたダメージ | 造成伤害 / 受到伤害 | 준 대미지 / 받은 대미지 |
| Player / Player %d | Jugador / Jugador %d | Jogador / Jogador %d | Joueur / Joueur %d | Spieler / Spieler %d | Игрок / Игрок %d | プレイヤー / %dP | 玩家 / 玩家%d | 플레이어 / 플레이어 %d |
| Continue / Retry / Quit | Continuar / Reintentar / Salir | Continuar / Tentar de novo / Sair | Continuer / Réessayer / Quitter | Weiter / Nochmal / Beenden | Продолжить / Повторить / Выйти | つづける / リトライ / やめる | 继续 / 重试 / 退出 | 계속 / 재도전 / 그만두기 |
| Back / OK / Cancel | Atrás / Aceptar / Cancelar | Voltar / OK / Cancelar | Retour / OK / Annuler | Zurück / OK / Abbrechen | Назад / OK / Отмена | もどる / OK / キャンセル | 返回 / 确定 / 取消 | 돌아가기 / 확인 / 취소 |
| Success / Failure / Complete / New record! | ¡Éxito! / Fallo / ¡Completado! / ¡Nuevo récord! | Sucesso! / Falhou / Concluído! / Novo recorde! | Réussi ! / Échec / Terminé ! / Nouveau record ! | Geschafft! / Verloren / Abgeschlossen! / Neuer Rekord! | Успех! / Провал / Пройдено! / Новый рекорд! | 成功! / 失敗 / コンプリート! / 新記録! | 成功! / 失败 / 完成! / 新纪录! | 성공! / 실패 / 컴플리트! / 신기록! |

### 3.4 Fighters

Latin-script languages (es, pt-BR, fr, de) keep the English names, as Nintendo does. The others use the official
names:

| English | ru | ja | zh-Hans | ko |
|---|---|---|---|---|
| Mario | Марио | マリオ | 马力欧 | 마리오 |
| Dr. Mario | Доктор Марио | ドクターマリオ | 马力欧医生 | 닥터 마리오 |
| Luigi | Луиджи | ルイージ | 路易吉 | 루이지 |
| Bowser | Боузер | クッパ | 酷霸王 | 쿠파 |
| Peach | Пич | ピーチ | 碧姬公主 | 피치 |
| Yoshi | Йоши | ヨッシー | 耀西 | 요시 |
| Donkey Kong | Донки Конг | ドンキーコング | 森喜刚 | 동키콩 |
| Captain Falcon | Капитан Фалкон | キャプテン・ファルコン | 飞隼队长 | 캡틴 팔콘 |
| Ganondorf | Ганондорф | ガノンドロフ | 加侬多夫 | 가논돌프 |
| Falco | Фалко | ファルコ | 法尔科 | 팔코 |
| Fox | Фокс | フォックス | 火狐 | 폭스 |
| Ness | Несс | ネス | 奈斯 | 네스 |
| Ice Climbers † | Ледолазы | アイスクライマー | 攀冰者 | 아이스 클라이머 |
| Kirby | Кирби | カービィ | 卡比 | 커비 |
| Samus | Самус | サムス | 萨姆斯 | 사무스 |
| Zelda | Зельда | ゼルダ | 塞尔达 | 젤다 |
| Sheik | Шейк | シーク | 希克 | 시크 |
| Link | Линк | リンク | 林克 | 링크 |
| Young Link | Юный Линк | こどもリンク | 小林克 | 어린 링크 |
| Pichu | Пичу | ピチュー | 皮丘 | 피츄 |
| Pikachu | Пикачу | ピカチュウ | 皮卡丘 | 피카츄 |
| Jigglypuff | Джиглипафф | プリン | 胖丁 | 푸린 |
| Mewtwo | Мьюту | ミュウツー | 超梦 | 뮤츠 |
| Mr. Game & Watch | Мистер Гейм энд Уотч | Mr.ゲーム&ウォッチ | Game & Watch先生 | Mr. 게임&워치 |
| Marth | Март | マルス | 马尔斯 | 마르스 |
| Roy | Рой | ロイ | 罗伊 | 로이 |

### 3.5 Stages (tournament set, plus the commonly named ones)

| English | es | pt-BR | fr | de | ru | ja | zh-Hans | ko |
|---|---|---|---|---|---|---|---|---|
| Battlefield | Campo de batalla | Campo de batalha | Champ de bataille | Schlachtfeld | Поле битвы | 戦場 | 战场 | 전장 |
| Final Destination | Destino Final | Destino Final | Destination finale | Letzte Station | Последний рубеж | 終点 | 终点 | 종점 |
| Yoshi's Story † | Yoshi's Story | Yoshi's Story | Yoshi's Story | Yoshi's Story | Yoshi's Story | ヨースター島 | 耀西故事 | 요스타 섬 |
| Fountain of Dreams | Fuente de los Sueños | Fonte dos Sonhos | Fontaine des rêves | Traumbrunnen | Фонтан снов | いずみの里 | 梦之泉 | 꿈의 샘 |
| Pokémon Stadium | Estadio Pokémon | Estádio Pokémon | Stade Pokémon | Pokémon-Stadion | Стадион покемонов | ポケモンスタジアム | 宝可梦竞技场 | 포켓몬 스타디움 |
| Dream Land N64 | Dream Land N64 | Dream Land N64 | Dream Land N64 | Dream Land N64 | Страна грёз N64 | プププランド(64) | 噗噗噗之国(64) | 푸푸푸랜드(64) |
| Random stage | Escenario aleatorio | Cenário aleatório | Stage aléatoire | Zufällige Stage | Случайная арена | ランダム | 随机场地 | 랜덤 |

The remaining 23 stages follow the same rule: official name where Nintendo localized it, otherwise English in
Latin scripts and a transliteration elsewhere. The full list goes into the glossary file in phase 3.

## 4. How the launcher's choice reaches the game

### 4.1 What happens today

- The launcher writes `language=<code>` to `launcher.ini` (Windows `port/app/launcher.cpp`, Linux
  `port/linux/launcher/core/lang_core.cpp`) and restarts itself to apply it.
- The game's host reads the same line once, when the F1 panel starts (`settings_lang::init`), falling back to the
  system language, and translates the panel from `lang/pc-settings/<code>.txt`.
- Separately, the PC setting **Game language** (`gamelanguage 0|1|2` in the settings file:
  the game's own choice, Japanese, English) answers the game wherever it reads its saved language
  (`lblanguage.c` patch in `melee-native.patch`; `saved_language` redirects in `host.cpp` for the static recomp).
  It is not tied to the launcher.

### 4.2 Proposal

1. **One language for the whole game, read once at host start.** Call `settings_lang::init` before the game
   boots instead of when the panel first opens, so every host overlay, the Redesigned UI and the game library
   see the same code from the first frame. Keep the existing fallback (launcher.ini, else the system's language,
   else English). The launcher already restarts on a change; the game picks it up on its next start, and the F1
   panel can say so next to the language line.
2. **Rename the lookup to what it now is.** `settings_lang` becomes a general `ui_lang` with one table per
   domain, each a plain file under `lang/`: `pc-settings/` (as now), `overlays/` (section 2 A),
   `redesigned/` (B), `game/` (C, game-side port text), and optionally `disc/` (D). Same file format
   (`English = translation`, `#` comments, `\n`), same rule that a missing line shows English. Shared words come
   from one glossary (`lang/glossary/<code>.txt`, section 3) so "Stock" is the same word in the settings, the
   overlays and the menus.
3. **Expose it to the game library.** Add to `MuHostApi` (`port/runtime/abi/mu_host.h`, bumping
   `MU_HOST_API_VERSION`): `const char* (*ui_language)(void)` and `const char* (*ui_text)(const char* domain,
   const char* english)`. The shim calls `ui_text("game", "...")` where it builds SIS text today. A game library
   built against an older host keeps English.
4. **Game language follows the launcher.** Done: the launcher's language picker decides the game's language, and
   the F1 settings no longer have a Game language row. A launcher in Japanese gives the Japanese game (menus,
   names, announcer); every other language gives the English one. `host::game_language_choice()` resolves it for
   both engines; `--language japanese|english` still forces either for scripted runs; a saved `gamelanguage`
   line is ignored.
5. **Display only.** Nothing here may change what the simulation reads. The disc language already differs between
   players online today (JP/US saves) without desyncs, but `.dat` and `.usd` files differ in size, so the heap
   checks that the title demo and stage loads do (`host.cpp` title demo note) must be re-run with the Japanese
   files. Replays and online stay unaffected because text is looked up locally on each side.
6. **Fonts follow the language.** The host already merges a system CJK face into the settings fonts. Extend
   that to every ImGui face used in game (Esc menu label font, Redesigned UI display/heading/body faces, practice
   and training fonts) and add Cyrillic coverage for the Barlow faces (merge Noto Sans / DejaVu, already in the
   Linux candidate list). On Windows the existing candidates (Yu Gothic, Microsoft YaHei, Malgun Gothic, Segoe UI)
   cover all eight languages.

### 4.3 The glyph cache for Melee's text engine (unlocks source C, and D beyond en/ja)

Melee's runtime encoder (`hsd_3A64.c`, around line 205) maps each character to one of the 287 built-in glyphs and
drops anything else. Each glyph is a 32x32 4-bit texture (`TextGlyphTexture`, 512 bytes). Under `MU_NATIVE`:

- extend the encoder to accept UTF-8 and, for a character outside the table, ask the host for a glyph;
- the host rasterizes it from the same system font as the overlays into a 32x32 I4 tile, at Melee's glyph
  metrics (baseline and width taken from the built-in glyphs so mixed text lines up), and keeps it in a growing
  atlas;
- the encoder emits that atlas index, and the draw path (`hsd_3A76.c`, which today reads `HSD_SisLib_FontAtlas`
  or the file's own `sis->textures`) reads indices past 287 from the host atlas.

This also lets Japanese runtime text use kanji, lets player tags show any script, and is the base for source D.
Effort L (1-2 weeks) including the static recomp path, which needs the same three hooks as host redirects.
Until it lands, game-side strings for es/pt-BR/fr/de could be shown with accents folded (é→e, ß→ss), which is
readable but wrong, and ru/zh-Hans/ko must stay English.

### 4.4 Melee's own disc text in the other six languages (optional)

With the glyph cache in place: hook `HSD_SisLib_803A62A0` (the SIS archive load). For the English files, decode
each string from its glyph indices back to text (English strings use the built-in glyphs, so this is exact), look
the string up in `lang/disc/<code>.txt`, and re-encode the translation. Key the lines by **file and string
number** (`SdMenu#42 = ...`), not by Nintendo's English wording, so the repo never ships Nintendo's text; a small
tool prints the English from the player's own disc for translators working locally. Menu descriptions and results
first; trophies (`SdToy`) are the largest single block of text in the game and should be a separate, optional
pack.

## 5. Text in pictures

- **Melee's textures (E):** the port already loads Dolphin-format texture packs (`port/runtime/gx/texture_pack.cpp`,
  `Load/Textures/GALE01`, XXH64-named PNGs, with a dump mode). A per-language pack in `lang/textures/<code>/`,
  enabled automatically when the language matches and the pack exists, covers `READY/GO!/GAME!`, menu headers,
  CSS name plates and SSS stage names. This is art work, per language: list the textures with the dump, then
  redraw them. Japanese needs no pack (the disc has it).
- **The port's baked labels (F):** make the bake tools take a language and write one array per language
  (`mu_baked_friends_ja`, ...) with system fonts for that script, and pick the array from `ui_language()` at
  runtime. About 6 KB per label per language; fine for eight labels.

## 6. Work in order

| Phase | Work | Languages after it | Effort |
|---|---|---|---|
| 0 | Esc menu: route its labels, hints and quit dialog through the lookup. Translations for `BACK TO GAME`, `Quit game?` and others already exist in `lang/pc-settings/*.txt` but the draw code in `pc_settings.cpp` (`---- the Esc menu ----`) passes English straight to `AddText`. Also finish the known settings leftovers (names and units, status lines built from pieces). | all 9 | S |
| 1 | Language read at host start, `ui_lang` domains, glossary file, font merging on every in-game ImGui face. (Game language following the launcher is done.) | ja fully (disc + announcer) | M |
| 2 | Port overlays (A): Practice, training overlay, PhOB, arena, chat, lab, replay, net, sign-in, toasts, using the same extraction scripts as the settings (`/mnt/project-files/translate-settings/`). | all 9 for overlays | L |
| 3 | Redesigned UI (B): tables, menus, rules, results, HUD, pause; Cyrillic/CJK on its fonts; full stage list in the glossary. Recommend the launcher suggest the Redesigned UI to players on a language Melee does not have. | all 9 for menus/HUD with the Redesigned UI on | L |
| 4 | Glyph cache (4.3), `MuHostApi.ui_text`, then the game-side port text (C) module by module, most visible first: online pages and lobby, CSS panels, ranked, Stage Builder tile hints, then HP mode, Maker, Rogue, 20XX/TE, Stage Builder editor. | all 9 for port text in Melee's menus | XL (L + M per module) |
| 5 | Baked labels per language (F). | all 9 | S-M |
| 6 (optional) | Disc text (D) for menus and results, then trophies; texture packs (E). | six more for Melee's own text | L each, art per language |

### 6.1 Done so far

- Phase 0: the Esc menu. The launcher's language picker also sets the game's own language (Japanese or English).
- Phase 1, fonts: every in-game ImGui face (the F1 faces, Barlow and JetBrains Mono, the arena's and the Lab view's)
  gets a system font with the language's script merged under it (`settings_merge_script_font`, `cfg.DstFont`).
- Phase 2, overlays: Practice menu and Training menu, chat and lobby, training overlay, replay bar and its toasts,
  replay viewer and the replay coach's readouts and tips, network panel, the coming-soon sticker and the YouGame
  sign-in box. The sign-in box translates a line a sentence at a time and matches the lines that carry a name or a
  number against patterns (`signin_overlay.cpp`, `shown`).
- Phase 3, Redesigned UI: `theme::ui_text` looks every string up where the theme measures and lays out text
  (`text_width`, `layout_text`, `fit_text`), so a label and its width always agree. `draw_wrapped_text` breaks
  Chinese, Japanese and Korean between characters. Words for the menus, online menu, select screens, pause,
  results, rules, ranked splash, main menu and its descriptions, fighters and the tournament stages are in
  `lang/pc-settings/`.

- Phase 2, the rest: the arena room panel translates where it measures and draws (`arena_panel.cpp`, `tr`, with
  `fill` for lines that carry a name or a number, and a wrap that breaks Chinese, Japanese and Korean between
  characters). The Lab view's fighter names and notices, PhOB's menu titles and descriptions (through the Practice
  menu's text, which already translates) and PhOB's F1 rows.
- Phase 3, the rest: the stages outside the tournament set. The select screen's door draws the fighter's whole name
  through `fit_text`, so it was already translated; the two-line names in `tables.inl` (`line1`, `line2`) are not
  drawn anywhere.

Still open: PhOB's deeper pages (each setting's help, the controls list, PhobScope readouts), the Lab packs'
download progress (built from a name and a size in `updater.cpp`), and phases 4 to 6. Online pages drawn by Melee's
own engine (the classic UI) wait for the glyph cache in phase 4.

## 7. Drawing the new text in the right style and size (simplest way)

The rule: new text is drawn by whatever already draws the English in that place, with that place's font, size and
box, and the translation is squeezed to the English's box rather than moving anything. One lookup, three drawing
paths.

### 7.1 One lookup for everything

`ui_lang::text(domain, english)` on the host, the same call through `MuHostApi.ui_text` in the game library. Files
stay `English = translation`. Nothing about style or size lives in the language files; translators only give words.
A missing line shows English, so a half-done language never breaks a screen.

### 7.2 Port overlays and the Redesigned UI (ImGui)

- **Style:** wrap each literal at its draw call (`AddText(font, size, pos, col, ui_lang::text("overlays", "..."))`).
  Font, size, colour and position stay as they are. The only font work is giving every in-game face the missing
  scripts at the same pixel size, with `settings_merge_script_font` (already written for the F1 panel): the Esc
  menu label font, the Redesigned UI display/heading/body faces, the practice and training fonts. Bold system CJK
  faces (Yu Gothic Bold, Microsoft YaHei Bold, Malgun Gothic Bold, Noto Sans CJK Bold) for bold Latin faces, so
  headings keep their weight.
- **Size:** one helper, `fit_text(font, size, max_width, text)`, that keeps the size when the text fits the box the
  English was drawn in, and otherwise lowers it down to 80% of the size, then ellipsizes. Use it where a label sits
  in a fixed box (buttons, rails, tiles, HUD plates); free text and wrapped paragraphs keep wrapping as now.

### 7.3 Port text in Melee's own text engine (SIS)

This is where "Melee's style" matters most, because the text sits next to Melee's own. The engine draws each
character as a 32x32 4-bit tile with a left/right width pair; codes `0x2000`-`0x3FFF` are the 287 built-in tiles
(`HSD_SisLib_FontAtlas`, widths in `HSD_SisLib_8040CB00`), `0x4000`+ are tiles carried by the loaded SIS file
(`sis->textures`, `sis->kerning`). The simplest extension adds a third range for tiles the port makes:

1. **Range:** codes `0x6000`+ index a host-owned tile table (512-byte I4 tiles plus a width pair each). The encoder
   (`hsd_3A64.c`) asks the host for a code when a UTF-8 character is not in the built-in table; the draw and measure
   paths (`hsd_3A76.c`, at its `glyph_idx < 0x4000U` tests) read `>= 0x6000` from the
   host table. Three small `#ifdef MU_NATIVE` hunks; the static recomp gets the same through its host redirects.
2. **Tiles made from Melee's own tiles first, so the style is exact:**
   - accented Latin for es, pt-BR, fr, de (á é í ó ú à è ù â ê î ô û ä ë ï ö ü ñ ç ã õ and capitals): the built-in
     letter's tile with a mark stamped above (or the cedilla below) at the same stroke width; the marks cut from
     built-in tiles (`’` for acute and grave mirrored, `＾`, `〜`, `・` doubled for the diaeresis). `ß` is
     drawn as `ss`. That covers every character the four Latin languages need without any outside font.
   - Cyrillic letters that are Latin shapes (А В Е К М Н О Р С Т Х а е о р с у х, and Ё/ё as Е/е with the diaeresis)
     are the Latin tiles; the rest (Б Г Д Ж З И Й Л П У Ф Ц Ч Ш Щ Ъ Ы Ь Э Ю Я and lower case) are drawn as in the
     next point.
3. **Everything else rendered from a system font fitted to Melee's tiles:** rasterize at 16x, scaled so the cap
   height and stroke match the built-in `Ｈ` and kana tiles (measured once from `HSD_SisLib_FontAtlas`
   at start), on the same baseline, down to a 32x32 coverage tile quantized to 4 bits; the width pair from the
   tile's ink bounds plus the built-in letters' average side bearing. Fonts: the same candidates as the settings
   (Bold faces preferred). This gives Cyrillic, kanji beyond the 15 built in, Chinese and Hangul. It is the same
   approach `tools/bake_online_labels.py` already uses to match native menu text, done at runtime.
4. **Size:** each tile is the same 32x32 cell, so the Text's own scale (`font_size`, `x80`) sizes new characters
   exactly like the English around them. For width, use Melee's own box fitting (`sisFitLineToBox`, the per-text
   fitting the game uses for long names): wherever the shim draws a translated string, give the text a fitting
   width equal to the English string's measured width (or the row's existing box), so a longer translation is
   squeezed horizontally like Melee's long fighter names and never overflows. Past a 0.7 squeeze the line is too
   long for the place and is flagged (7.5).

### 7.4 Baked label pictures

Run the existing bake tools once per language with that script's bold system font and the same fitted parameters
(cap height, weight, outline, slant), emitting one array per language, and choose the array by language at runtime.
Same style rules as today, no runtime cost.

### 7.5 A check for every language file

`tools/check_game_text.py`: for each translation, measure it with the built-in widths (SIS lines) or the overlay
fonts (ImGui lines) against its English, and list lines that need more than the allowed squeeze, characters no font
on the build machine has, and format strings whose placeholders differ. Run in `python-checks`, so a translation
that would overflow a box is caught before a release instead of on screen.

## 8. Open questions

- **Nintendo's text.** Phases 0-5 translate only the port's own words. Phase 6 publishes translations of
  Melee's menus and trophies, which are derivative of Nintendo's text, in a project whose rule is "nothing from the
  game is included". Keying by string number keeps the English out of the repo, but the translations are still
  ours to decide on. Fan translation packs are common for Melee mods; it is still a call for the maintainers.
- **Native review.** The proposals in section 3 (and the existing settings files) were written without native
  speakers. Terms marked † come first in a review.
- **Upstream.** The F1 translations were merged upstream (Hero88go/melee-unlocked). Phases 0-3 touch only host
  code and `lang/`, so they can go upstream as they are; phase 4 changes the decomp patch and the host API version
  and should be proposed upstream before it is built here, so the fork does not drift.
