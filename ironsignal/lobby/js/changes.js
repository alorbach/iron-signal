// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
// What players notice in every version, the newest first. The game shows it (js/changelog.js), and web/notes.mjs makes the text of the
// release on GitHub from it. Only data, so that both can read it.
//
// version: versionCode of build.gradle. date: the day of the release (YYYY-MM-DD). Without one the version is in the making and the game
// does not show it yet. Every line stands in both languages, in the words of a player:
//   balance   what changes a battle: prices, strengths, building times, rules, how the computer and the units act. With the old and the
//             new value, if there is one. The reason and the way back stand in RULE_CHANGES.md.
//   added     what is new or better
//   fixed     what was broken
export const KINDS = ['balance', 'added', 'fixed'];

export const CHANGES = [
  {
    version: 54,
    date: '2027-01-02',
    fixed: [
      { de: 'Die Links zu GitHub führen zur neuen Adresse des Projekts. Am Spiel selbst hat sich nichts geändert.',
        en: 'The links to GitHub lead to the new address of the project. The game itself has not changed.' },
    ],
  },
  {
    version: 53,
    date: '2026-12-31',
    fixed: [
      { de: 'Wer auf Handy oder Tablet ganze Gruppen auswählt und das Plus antippt, behält deren kleinste Nummer: Aus 1 und 2 wird 1. Bisher wurde daraus 3, und die 1 stand leer daneben.',
        en: 'If you select whole groups on a phone or tablet and tap the plus, they keep their lowest number: 1 and 2 become 1. Until now they became 3, with an empty 1 beside it.' },
    ],
  },
  {
    version: 52,
    date: '2026-12-30',
    added: [
      { de: 'Auf Handy und Tablet ist die Taste für Gruppe 1 immer da. Solange sie blass ist, speichert ein Tipp darauf die ausgewählten Einheiten. Das Plus darüber legt weitere Gruppen an.',
        en: 'On phones and tablets, the button for group 1 is always there. While it is pale, a tap on it stores the selected units. The plus above it adds more groups.' },
    ],
  },
  {
    version: 51,
    date: '2026-12-29',
    added: [
      { de: 'Die Android-App lädt und installiert neue Versionen selbst, ohne Umweg über den Browser. Das gilt ab dem nächsten Update, und beim ersten Mal fragt Android um Erlaubnis.',
        en: 'The Android app downloads and installs new versions itself, without the browser. This starts with the next update, and Android asks for permission the first time.' },
    ],
  },
  {
    version: 50,
    date: '2026-12-29',
    fixed: [
      { de: 'Sammler schneiden auf dem Weg zur Raffinerie nicht mehr deren Ecke.',
        en: 'Harvesters no longer cut the corner of the refinery they drive to.' },
      { de: 'Wer eine Online-Partie verlässt und gleich ein neues Spiel öffnet, bleibt darin, wenn die alte Partie gewertet wird.',
        en: 'If you leave an online match and open a new game at once, you now stay in it when the old match is scored.' },
      { de: 'Die nächste Mission beginnt wieder bei den eigenen Truppen. Bisher zeigte das Bild nach einem Sieg oder einer Niederlage oft die Mitte der Karte.',
        en: 'The next mission starts at your own troops again. After a victory or a defeat, the view often showed the middle of the map instead.' },
      { de: 'In Mission 7 der Eisenwacht und Mission 12 des Schwarzkerns greifen nach dem Alarm jetzt alle übrigen Wachen an. In Mission 12 der Eisenwacht tun das nach 17 Minuten die letzten Angreifer. Bisher blieben sie stehen.',
        en: 'In mission 7 of the Eisenwacht and mission 12 of the Schwarzkern, all remaining guards now attack after the alarm. In mission 12 of the Eisenwacht, the last attackers do so after 17 minutes. Until now they stayed where they were.' },
      { de: 'Meldungen über Gerettete und Transporter erscheinen in der Kampagne jetzt auf Deutsch. Nach einem Neustart meldet das Spiel keinen versenkten Transporter mehr, den es nicht gab.',
        en: 'In the campaign, messages about rescued people and transports now appear in German too. After a restart, the game no longer reports a sunk transport that never existed.' },
    ],
  },
  {
    version: 49,
    date: '2026-12-29',
    balance: [
      { de: 'Einheiten, die sich gegenseitig den Weg versperren, machen nach einigen Sekunden Platz. Ist ein Ziel dauerhaft nicht erreichbar, endet der Befehl nach 45 Sekunden, und Sammler arbeiten weiter.',
        en: 'Units that block each other make room after some seconds. When a goal stays out of reach, the order ends after 45 seconds, and harvesters go back to work.' },
      { de: 'Der Computergegner baut sich im Gefecht den letzten Weg aus seiner Basis nicht mehr zu.',
        en: 'In a skirmish the computer no longer closes the last way out of its own base with buildings.' },
      { de: 'Raffinerie, großes Kraftwerk, Technikzentrum, Werkstatt, Bahnhof und einige Wohnhäuser versperren jetzt jedes Feld, auf dem sie stehen. Der Weg der Sammler zur Raffinerie bleibt frei.',
        en: 'Refinery, advanced power plant, tech center, service depot, train station and some houses now block every cell they stand on. The way of the harvesters to the refinery stays open.' },
    ],
    added: [
      { de: 'Die Karte lässt sich am rechten Rand etwas weiter schieben, damit kein Gelände mehr unter der Minimap verborgen bleibt.',
        en: 'The view goes a little past the right edge of the map, so that no land stays hidden below the small map.' },
      { de: 'Dieser Changelog, zu finden unten auf der Startseite.',
        en: 'This changelog, at the bottom of the start page.' },
    ],
    fixed: [
      { de: 'Fahrzeuge fahren nicht mehr durch Gebäude und überlappen sich nicht mehr.',
        en: 'Vehicles no longer drive through buildings or overlap each other.' },
    ],
  },
  {
    version: 48,
    date: '2026-12-28',
    added: [
      { de: 'Die Startknöpfe zeigen, wie weit die Spieldaten geladen sind.',
        en: 'The start buttons show how much of the game data is loaded.' },
    ],
    fixed: [
      { de: 'Bricht die Verbindung beim Laden im Browser ab, geht es an derselben Stelle weiter. Vorher konnte die Seite endlos warten.',
        en: 'When the connection breaks while the browser loads the game, the download goes on where it was. Before, the page could wait forever.' },
    ],
  },
  {
    version: 47,
    date: '2026-12-28',
    added: [
      { de: 'Mehrere Einheiten auf einmal bestellen: Jeder weitere Klick oder Tipp auf das Bild bestellt eine mehr, bis zu 20 je Fabrikart. Preise und Bauzeiten bleiben gleich.',
        en: 'Order several units at once: every further click or tap on the picture orders one more, up to 20 for each kind of factory. Prices and building times stay the same.' },
      { de: 'Aufgeräumte Tasten am Handy: Seltene Befehle liegen hinter den drei Punkten, und nur belegte Gruppen sind zu sehen.',
        en: 'Tidier buttons on phones: rare orders are behind the three dots, and only groups in use are shown.' },
      { de: 'Am Handy beginnt das Gefecht näher am Geschehen, und die Minimap ist kleiner, solange die Bauleiste offen ist.',
        en: 'On phones a battle starts closer to the action, and the small map shrinks while the building list is open.' },
      { de: 'Ist im Bild kein Bauplatz frei, springt die Ansicht am Handy zum nächsten. Hat das Baufahrzeug keinen Platz zum Aufbauen, sagt das Spiel es.',
        en: 'When there is no free building ground in the picture, the view on phones moves to the next one. The game says so when the construction vehicle has no room to unfold.' },
    ],
    fixed: [
      { de: 'Der Auswahlrahmen und "Alle im Bild" verraten keine Gegner mehr in unerforschtem Gebiet.',
        en: 'The selection frame and "select all in view" no longer give away enemies in unexplored land.' },
    ],
  },
  {
    version: 46,
    date: '2026-12-28',
    added: [
      { de: 'Schärfere Minimap mit weichen Küsten, runden Einheiten und Gebäuden in ihrer echten Form.',
        en: 'A sharper small map with smooth coasts, round units and buildings in their real shape.' },
    ],
  },
  {
    version: 45,
    date: '2026-12-28',
    added: [
      { de: 'Die erste öffentliche Version, im Browser und als Android-App: zwei Kampagnen mit je 14 Missionen, eine Einführung, Gefechte auf 23 Karten und Online-Partien mit Rangliste.',
        en: 'The first public version, in the browser and as an Android app: two campaigns with 14 missions each, a training, skirmishes on 23 maps and online matches with a ranking.' },
    ],
  },
];

export const released = () => CHANGES.filter(change => change.date);
