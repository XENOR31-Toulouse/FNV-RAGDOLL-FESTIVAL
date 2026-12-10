# NV Reactive Ragdoll

Plugin xNVSE pour Fallout New Vegas : morts réactives pilotées par la physique Havok, inspirées d’Euphoria. Le mod est autonome : il remplace le mod Ragdolls (ne pas les activer ensemble). Conception : [docs/00-conception.md](docs/00-conception.md).

État : version 0.35.0-alpha, **pas encore testée en jeu** (les calculs d'équilibre sont vérifiés hors du jeu par `test.cmd`). Les PNJ vivants restent ceux du jeu de base : tout se joue à leur mort, façon Euphoria, exagérée. Presque chaque mort (tir à la tête compris) commence par une **agonie debout** : ses jambes le portent en poussant sur le sol, il se retient, fait des pas pour se rattraper quand la balle ou son élan le déséquilibrent (point de capture), mouline des bras, regarde son tireur, porte la main à sa blessure, encaisse les balles suivantes (jambe touchée qui flanche, bras qui pend, dos qui plie). Il tombe quand il perd vraiment l'équilibre ou que ses forces sont parties, se protège en tombant, puis se tord au sol. Explosions, feu et courant ont leurs propres morts ; les créatures ont un modèle plus simple.

## Nouveautés 0.35.0-alpha — alpha de finalisation

- Contacts de chute humanoïdes : estimation de la région des chocs par les décélérations verticales des os bas, la vitesse du centre de masse et le retrait de la gravité. Les mesures comparent les vitesses après les propres impulsions du plugin. Le mode TerrainAware exige un contact natif pour la région candidate.
- Relâchement temporaire des articulations de la région touchée, mains rapprochées pour la protection de la tête et autorité musculaire réduite pendant les roulades et glissades estimées. Aucun frein externe ou rebond artificiel : Havok garde les collisions, les restitutions et la trajectoire.
- Au sol, enveloppe d'extinction à pente continue et fin anticipée possible uniquement dans le dernier tiers de la durée, si tous les corps dynamiques sont suffisamment calmes. Une nouvelle chute après l'entrée au sol suspend les efforts et invalide leurs cibles sans réinitialiser la minuterie. Un relâchement final engagé n'est jamais relancé.
- Réglages par défaut inchangés : morts adaptatives actives, réactions vivantes et lectures expérimentales désactivées. Vérification automatique du ZIP, de la DLL PE32 x86, des réglages et du menu. [Protocole final d'essai](docs/validation-v035.md).

Le premier choc et la roulade restent des inférences, pas une mesure de la normale, de la force ou du point de contact. Aucun nouvel offset ni hook. Cette alpha n'est pas déclarée stable avant des essais dans FalloutNV.exe.

## Nouveautés 0.34.0-alpha

- Relâchement des humanoïdes adaptatifs : enveloppe de vitalité à pente continue, sans rallonger la durée de maintien. La vitalité observée ne remonte pas après un impact ou un recalage de l'horloge.
- Chaque jambe développe un relâchement lissé selon sa capacité, sa charge et l'affaissement observé. La hauteur du bassin diminue en fonction des appuis porteurs dans l'amplitude fSag. Une jambe saine ne flanche pas du seul fait de porter la charge.
- La pose mémorisée relâche ensemble le rappel et l'amortissement des jambes, y compris au début de la chute. La transition temporelle de la pose du corps converge vers fFallPose. Le guidage léger du genou sur un appui chargé réutilise la géométrie à deux segments ; il ne force pas un angle de flexion.
- Les forces opposées et la projection conservatrice existantes restent en place. Aucun nouvel offset, hook ou réglage MCM. Les modes historiques, vivants et élémentaires ne changent pas. Les observations de charge et les limites anatomiques restent approximatives.

## Nouveautés 0.33.0-alpha

- Contrepoids des bras pendant le maintien debout des humanoïdes adaptatifs : les cibles réagissent au point de capture, à la vitesse relative aux appuis, à l'inclinaison et à la rotation mesurées du tronc. La mesure précède le rappel angulaire du tronc ; elle ne confond donc pas ce rappel avec la rotation initiale.
- Les bras alternent avec la jambe qui effectue le pas. Les cibles sont lissées dans le repère du tronc, bornées à 93 % de la portée estimée, et ne traversent pas le plan médian depuis l'épaule. Le geste vers la blessure conserve sa priorité ; la pose relâche son autorité en proportion de la demande réelle, de la vitalité et de la capacité du bras.
- Le réglage fArms reste utilisé et zéro désactive ce nouveau geste. Le mode historique, les réactions vivantes et élémentaires restent inchangés. Aucun nouvel offset, hook ou réglage MCM. Ce sont des heuristiques musculaires, non un solveur de contrepoids exact.

## Nouveautés 0.32.0-alpha

- Pas de rattrapage adaptatifs : interpolation quintique du déplacement et arche lissée à vitesse nulle aux extrémités, pour limiter les changements brusques de cible des pieds.
- Après la durée nominale, le contrôleur vérifie la proximité de la cible et la vitesse relative du pied. Il autorise au plus 120 ms supplémentaires pour terminer le geste, sans rallonger la réaction. Un pied en cours de pose n'est pas compté comme appui.
- Un pas est abandonné si la jambe porteuse perd son appui estimé ou devient trop faible, ou si l'ancre mobile devient invalide. En mode TerrainAware, la pose requiert toujours une observation native d'appui. Par défaut, elle reste une estimation cinématique, pas une preuve de contact.
- Chronométrage adaptatif robuste au rebouclage de l'horloge de réaction. Aucun nouvel offset, hook ou réglage MCM. Le mode historique conserve son comportement.

## Nouveautés 0.31.0-alpha

- Portée des membres : après projection conservatrice des impulsions et avant le plafond global, deux passes réduisent les variations de vitesse radiales qui aggraveraient une extension au-delà de la portée capturée (marge de 5 %). La correction centrale conserve les quantités de mouvement linéaire et angulaire ; elle ne supprime pas l'élan externe initial. Ce garde-fou est réservé aux humanoïdes entièrement dynamiques dont la géométrie est connue, et ne remplace ni les contraintes natives, ni une véritable limite de flexion articulaire.
- Les longueurs sont remises à zéro lors d'une nouvelle capture ; leur signature est vérifiée même quand aucune pose n'est utilisée. Les anciennes observations sont invalidées lors d'un changement de squelette.

- Coordination des contrôleurs : la pose mémorisée réduit aussi son amortissement quand un bras protège le corps, atteint une blessure ou participe à l'équilibre, ou quand une jambe effectue un pas. La jambe porteuse et le tronc conservent leur autorité.

Aucun nouvel offset ni hook. La géométrie se fonde sur les centres de masse, et non sur les pivots réels.

## Nouveautés 0.30.0-alpha

- Synchronisation : aucun rattrapage d'impulsion après un intervalle moteur supérieur à 75 ms ou PSI supérieur à 50 ms. Entre 50 et 75 ms en mode normal, les forces restent plafonnées à 50 ms mais les observations utilisent l'intervalle réel. Les observations cinématiques, pas et ancres de contact sont invalidés sans rallonger la réaction. Le mode PSI reste expérimental, et les durées restent basées sur l'horloge de réaction ; il ne s'agit pas d'un hook de sous-pas Havok.
- Budget de huit prédictions d'impact facultatives par image (au plus seize rayons de prédiction), avec rotation de l'ordre des acteurs. Les rayons nécessaires pour confirmer les appuis ne sont pas soumis à ce budget.
- bPerformanceLog affiche aussi les avances, attentes et recalages PSI, les images longues ignorées et les prédictions différées.
- Mort électrique : oscillations intégrées de 4 à 6 Hz, phases propres aux articulations et couples opposés entre os dynamiques. La réaction vivante électrique optionnelle utilise aussi des impulsions intégrées. Les réglages de force restent utilisés, mais leur réponse effective change.
- Feu : les cibles des mains évoluent continûment dans le repère du tronc et les jambes oscillent par couples internes limités, au lieu de recevoir des impulsions aléatoires indépendantes. Les effets vivants du feu restent inchangés.

Aucun nouvel offset ni hook ; les modes natifs restent optionnels. Aucun gain de performances mesuré dans le jeu.

## Nouveautés 0.29.0-alpha

- Réactions vivantes (opt-in) : une tâche de chute attend l'état de renversement natif et abandonne immédiatement son contrôle au retour à l'animation. Un changement de squelette met fin à une tâche vivante.
- Mise en force et relâchement progressifs des muscles et du feedback partiel ; les parents animés restent sous l'autorité du moteur. Les demandes différées de feedback identifient la génération de tâche, et ne peuvent pas activer un ancien événement sur une nouvelle tâche.
- Les chutes non mortelles entièrement dynamiques bénéficient également de la projection conservatrice et des réflexes directionnels ; le feedback natif partiel en reste exclu.
- Préparation du relevage (TerrainAware + RecoveryAssist) : vitesse relative aux appuis, appuis confirmés pendant 100 ms avant le redressement, portée anatomique des membres, abandon en cas de perte de contact. La préparation est exclusive des autres contrôleurs musculaires et ne force aucune animation.

Les fonctions vivantes restent désactivées par défaut. Aucun nouvel offset mémoire ni hook. Le plugin ne force pas l'état de relevage du moteur, et ne prétend pas posséder son feedback natif.

## Nouveautés 0.28.0-alpha

- Gestion des combats chargés : une mort confirmée en attente de ragdoll n'est plus évincée par un impact spéculatif ou une réaction vivante. Une nouvelle mort peut remplacer une tâche vivante lorsque le plafond est atteint, mais ne coupe pas les morts déjà actives. Une activation de feedback natif sans tâche correspondante est abandonnée.
- Saisies expérimentales : préparation des impulsions linéaires et angulaires des deux corps avant écriture ; pas d'application d'une demi-paire en cas de valeur numérique invalide. Les objets fixes ne transmettent pas une vitesse résiduelle artificielle.
- Mode TerrainAware : équilibre des humains et créatures dans le référentiel des appuis réels (vitesse de translation et de rotation au point de contact). Les pas humains sur un même support mobile suivent des ancres locales, recalculées seulement après confirmation du contact. En cas de perte de support ou déplacement discontinu, le pas est annulé ; les pas vers un autre support mobile non suivi sont refusés.

Le plafond d'acteurs reste inchangé. Aucun nouvel offset mémoire ni hook. La validation numérique ne garantit pas la sûreté d'une écriture native si les objets changent de durée de vie dans le moteur.

## Nouveautés 0.27.0-alpha

- Intégration PD implicite pour les tractions et les couples articulaires en mode adaptatif. L'amortissement seul ne peut plus inverser la vitesse relative ; les gains élevés et les pas de temps longs sont mieux tolérés dans le modèle numérique. Les plafonds du MCM et l'action/réaction restent en place.
- Calcul des petits angles plus précis et évitement des résolutions de tenseur pour les couples négligeables. Réutilisation de la signature du squelette et de la matrice de rotation dans une même mise à jour, sans cache de pointeurs d'os entre les images.
- Tête/cou : regard limité dans le repère du tronc, partage du geste entre le cou et la tête lorsqu'ils sont dynamiques, lissage et légère flexion protectrice pendant la chute. Une blessure de la tête réduit aussi l'amortissement du cou. Les nouvelles réactions de la tête concernent le mode adaptatif des humanoïdes.

Les tests isolés ne représentent pas le solveur Havok : vérifier la raideur, les mouvements des bras/jambes et les effets aux différents framerates dans le jeu. Aucun nouveau hook ni offset mémoire.

## Nouveautés 0.26.0-alpha

- Validation numérique des deux côtés d'une traction ou d'un couple avant écriture ; les corps encore animés sont exclus des couples internes. Les limites négatives ou invalides sont refusées. La projection globale évite les écritures quand aucune vitesse n'a changé.
- L'observation de stabilisation au sol mémorise la vitesse après les actions musculaires, afin de ne pas interpréter ses propres impulsions comme un nouveau choc.

- Mode TerrainAware + BraceEnvironment (toujours expérimental, désactivé par défaut) : courte extrapolation balistique du tronc en deux segments, au maximum toutes les 100 ms, pour orienter le rayon de protection des mains. Le rayon de la main doit toujours retrouver une surface réelle atteignable ; aucune saisie ou poussée n'est créée par la prédiction.
- Mode TerrainAware : échantillonnage du relief autour du point d'arrivée du pied ; les pentes fortes, bords et résultats indisponibles sont refusés. Les rayons ne constituent pas un balayage volumique de la jambe.

Aucun nouvel offset mémoire ni hook. Les corrections numériques et de stabilisation sont actives par défaut. Les tests de rayons sont simulés, sans validation dans FalloutNV.exe.

## Nouveautés 0.25.0-alpha

- Les créatures utilisent par défaut un profil de pattes, une estimation cinématique des appuis et des impulsions opposées entre le tronc et les membres porteurs. Le mode adaptatif ne réduit plus artificiellement la gravité des créatures sans réaction opposée. Les modèles sans pattes identifiées ou sans appuis estimés suffisants tombent normalement.
- Le filtre de morphologie exclut les griffes issues de bras et évite de compter plusieurs doigts d'une même patte comme plusieurs appuis.
- Conservation globale du moment linéaire et angulaire des actions musculaires étendue aux créatures entièrement dynamiques ; corrections vers les pattes porteuses lorsque celles-ci sont identifiées.
- Le planificateur de pas expérimental distingue un rayon sans impact signalé d'un obstacle filtré ou d'une requête indisponible. Il refuse les trajectoires non vérifiées et essaie une cible alternative. Les rayons sont testés avec un monde simulé ; aucun nouveau hook natif.
- Les appuis par défaut sont des estimations, non une preuve de contact ; `bContactSupport=1` avec `bTerrainAware=1` exige toujours les contacts natifs. Les anciennes réactions restent accessibles en désactivant bAdaptiveDeaths.

## Nouveautés 0.24.0-alpha

- Posture initiale : mesure des deux jambes, orientation du tronc et vitesse verticale pour éviter de forcer le maintien debout sur un personnage bas, couché ou projeté verticalement. Le repère anatomique est conservé même pour une pose non debout.
- Impacts successifs : la sévérité module l'affaiblissement et le temps de maintien restant. Les membres peuvent perdre de la force aussi pendant la chute ou au sol, sans relancer la durée.
- Un ancien candidat de mort issu d'un impact non confirmé (plus de 200 ms) est remplacé par une réaction sans impulsion inventée ; un impact confirmé est conservé pendant l'attente de la physique. Cette fenêtre est une heuristique de corrélation des événements, pas une preuve de cause.

- Mouvements au sol : phases alternées d'effort et de repos, asymétrie par membre, cibles des mains adaptées à l'orientation du tronc et lissées. Le repli des jambes reste borné, sans extension artificielle.
- Limite de vitesse musculaire adaptée à la longueur des membres et à la gravité, sans dépasser le réglage MCM. Les forces opposées restent conservatrices.

Actif avec bAdaptiveDeaths=1, sans nouvel offset. Les tests de posture, d'ordre d'événements et de mouvements au sol restent à valider dans le jeu. La géométrie au sol n'est pas une détection de collision.

## Nouveautés 0.23.0-alpha

- Transfert progressif de charge selon la position du centre de masse et la capacité des jambes. Un pied sans appui perd immédiatement sa charge ; le calcul des impulsions opposées reste conservatif.
- Choix du pied de récupération selon sa force, celle de l'appui restant, la charge et la direction du déséquilibre. Pas latéraux et croisements limités, avec un arc de contournement approximatif hors TerrainAware. Aucun balayage du volume de la jambe ; le mode TerrainAware interdit le croisement et conserve ses trajectoires précédemment vérifiées par rayons.
- Fatigue locale par articulation, dépendant de l'écart de pose et de la vitesse angulaire relative. Elle affaiblit progressivement le maintien, les membres et le tronc, sans remplacer la durée de mort réglée dans le MCM.
- Le tronc perd progressivement son autorité de redressement et s'incline selon l'asymétrie des jambes.

Actif avec bAdaptiveDeaths=1, sans nouveau réglage ni offset mémoire. La fatigue est un modèle de comportement borné, non une simulation physiologique. Les appuis par défaut restent estimés. Les tests de géométrie et du mannequin ne valident pas les collisions et contraintes natives.

## Nouveautés 0.22.0-alpha

- Projection des variations de vitesse des muscles sur un système conservant la quantité de mouvement et le moment angulaire total (rotation des os ET déplacement des centres). L'élan initial du coup et les forces appliquées avant le passage du contrôleur restent intacts.
- Si le personnage est debout, la correction se répartit vers les jambes d'appui estimées ; sinon elle se répartit sur tout le corps. Plafond commun des variations de vitesse linéaire et angulaire, plutôt que des plafonds indépendants qui brisent la conservation. Le système est réservé aux humanoïdes entièrement dynamiques et ignoré lorsque la saisie expérimentale peut exercer une force externe.
- Moulinets de projection avec couples articulaires calculés à partir des tenseurs d'inertie, plutôt qu'une approximation scalaire. Partage de force progressif entre pose, réflexes de chute et mouvements au sol.

Actif avec bAdaptiveDeaths=1, sans nouveau réglage. Les propriétés de conservation sont testées à positions fixes sur des corps simulés ; il ne s'agit pas d'une preuve de stabilité du solveur Havok. Les appuis par défaut restent estimés, et cette projection peut nécessiter un ajustement de force en jeu. Aucun hook binaire ajouté.

## Nouveautés 0.21.0-alpha

- Réflexes de chute directionnels : appui avant, protection de la tête en arrière, asymétrie latérale et chute verticale. Le repère vient du tronc et des épaules. Les cibles sont mélangées et lissées plutôt que changées brutalement.
- Le réflexe de protection peut prendre temporairement le dessus sur la main portée à la blessure selon la vitesse de chute.
- Réponse aux rebonds : estimation d'une décélération externe à partir de la vitesse massique du ragdoll, en retirant l'accélération gravitationnelle et en échantillonnant après les impulsions du contrôleur. Elle oriente brièvement le réflexe ; aucune nouvelle force de collision n'est inventée. Ce n'est pas une identification certaine d'un contact du décor.
- Coordination douce des coudes et des genoux selon les deux longueurs des segments et le côté de flexion existant. Ce guidage n'est pas une IK complète et les contraintes Havok restent maîtresses des articulations.

Ces comportements sont actifs avec bAdaptiveDeaths=1, par défaut. Aucun nouvel offset ou hook natif. Vérifier les chutes dans le jeu, notamment les squelettes moddés et les rebonds contre le décor.

## Nouveautés 0.20.0-alpha

- Morts adaptatives : la phase de mouvements au sol attend une posture basse, une vitesse et une rotation faibles, et une accélération verticale stabilisée pendant plusieurs images. En mode TerrainAware, un contact est également nécessaire. Sans sol confirmé, la phase est abandonnée après un délai borné. Aucun redémarrage de leur durée si le corps est de nouveau projeté. Des seuils de sortie plus souples évitent que les gestes au sol interrompent eux-mêmes la phase.
- Longueurs des bras et des jambes mesurées sur le squelette capturé. Les cibles des jambes repliées sont relatives à une longueur fixe et non recalculées en raccourcissant le membre à chaque image.
- Les muscles de traction ne modifient plus les corps encore animés ; les vitesses non finies sont refusées.
- Écoute xNVSE OnDeath : lorsqu'aucun impact fatal exploitable n'est en attente, une mort peut démarrer les muscles sans impulsion artificielle, après une courte fenêtre permettant à OnHit de fournir son profil. Pas de maintien debout imposé à une mort sans impact connu.

Les améliorations de cette version sont comprises dans bAdaptiveDeaths=1, actif par défaut. La détection du sol hors TerrainAware reste une heuristique cinématique, pas une preuve de contact ; valider sur pentes, chutes longues et corps déjà couchés. L'événement OnDeath est documenté dans [xNVSE EventManager.cpp](https://github.com/xNVSE/NVSE/blob/master/nvse/nvse/EventManager.cpp), son ordre réel avec OnHit reste à vérifier en jeu.

## Nouveautés 0.19.0-alpha

- Morts adaptatives **activées par défaut** : durée de maintien, affaiblissement, rythme des pas et réflexes de protection varient avec la zone touchée et la violence du choc. Le choix reste dans la plage MCM et l'équilibre réel peut céder plus tôt.
- Capture de la pose au coup, avant transition et poussée ; attente de la confirmation de mort et d'un torse dynamique, avec repli sur le torse si l'os touché n'existe plus. Une pose dont le squelette ne correspond plus est abandonnée.
- Une impulsion totale répartie sur les os voisins, conservation de l'élan uniquement pour sa part non déjà transmise par le jeu, et absence de prolongation de l'agonie sur un coup supplémentaire.
- Les mains sont guidées dans la direction réelle de chute et leur cible est bornée à leur portée. Une jambe affaiblie n'est plus forcée à marcher avec une force minimale artificielle.

Le réglage `[Death] bAdaptiveDeaths=1` est actif dès l'installation ; les fonctions natives expérimentales restent désactivées. Cette version ne nécessite aucun nouveau patch binaire ni hook. Les tests de transition sont sur un mannequin ; vérifier l'ordre des événements OnHit et le comportement dans FalloutNV.exe.

## Nouveautés 0.18.0-alpha

- Relèvement assisté : conserve les mains/pieds porteurs et rapproche progressivement le tronc des appuis réels, sans continuer à marcher pendant un renversement. L'élan du coup fatal ne doit plus être transféré deux fois. F8 collecte aussi les signatures natives et le temps PSI (lecture seule, pour vérifier un futur hook).

- Profil morphologique des créatures à partir des membres porteurs distaux, polygone convexe d'appui et point de capture ; bipèdes, quadrupèdes et multipèdes ont des exigences de contact différentes. Les squelettes non reconnus n'ont pas d'assistance debout expérimentale.
- Limite des ragdolls pilotés réglable de 1 à 24 (8 par défaut), journal de coût CPU de la boucle des muscles facultatif. Pas de revendication de gain de FPS sans mesures en jeu.

- Pas de récupération alternatifs : cible idéale, pas plus court ou décalé, élévation adaptée, rejet d'obstacle détecté et temporisation des recherches infructueuses. Le rayon ne remplace pas un balayage de volume de la jambe.
- Un appui terrain doit être confirmé par un rayon et par un contact avec le même corps.
- Accroche expérimentale à masse effective (inertie des deux corps au point de contact) : impulsions opposées au même point, force et durée bornées. Cela reste une contrainte virtuelle et non un objet hkpConstraintInstance natif.
- Rejet de NaN/Inf et de certains paramètres incohérents, lecture du squelette bornée et déduplication des corps, calcul linéaire des extrémités.

## Nouveautés 0.16.0-alpha (expérimentales)

Cinq options désactivées par défaut, activables dans le MCM :
- `General:bNativeFeedback` : activation du feedback natif via le contrôleur du moteur, uniquement si son profil est disponible et activé. Capture de la pose avant la transition, activation différée sur la boucle principale, attente bornée des os dynamiques. Les membres dynamiques peuvent suivre la pose locale sans écrire dans leurs parents animés. Exige bLivingReactions et bLivingBalance.
- `General:bRecoveryAssist` : préparation physique du relèvement des humains vivants, pieds et mains vers les appuis, bassin aidé si contact réel. Le jeu reste maître du passage en animation de relèvement. Exige bLivingReactions et bTerrainAware.
- `Stand:bGripEnvironment` : ressort d'accroche souple sur un objet retrouvé dans les contacts, réaction opposée sur un objet mobile, rupture en force/extension/durée. Exige bTerrainAware et bBraceEnvironment. Pas de contrainte Havok persistante, pas de verrouillage des doigts.
- `Stand:bHavokClock` : échantillonnage du temps PSI de simulation du monde de chaque ragdoll ; pas de double mise à jour si la simulation n'avance pas. Ce n'est pas encore un hook sur chaque sous-pas.
- `Creatures:bContactSupport` : soutien par extrémités en contact, impulsions opposées au lieu d'annuler la gravité dans le vide. Générique, pas encore un modèle propre à chaque espèce. Exige bTerrainAware.

Référence PC 1.4.0.525 : [fnv_decomp, activation de feedback](https://github.com/momusdigital/fnv_decomp/blob/main/src/fallout/ai/actor_o2_nood_variant.cpp) et [hkpSimulation](https://github.com/momusdigital/fnv_decomp/blob/main/include/hkpSimulation.h). Aucun patch de code exécutable ni changement forcé d'état de relèvement. Les nouveaux appels et lectures natifs nécessitent des tests en jeu. Voir [validation 0.16](docs/validation-v016.md).

## Nouveautés 0.12.0-alpha

- [Protocole de validation en jeu](docs/validation-v012.md). Zone d'appui calculée uniquement sur les pieds posés, signature de squelette, impact différé dans le repère local de l'os et restauration des réglages natifs lorsque le mod est désactivé. Compilation et tests automatisés sous Windows x86 via GitHub Actions.

- Horloge basée sur le delta moteur et le multiplicateur VATS utilisés par xNVSE, pause/console suspendues, delta plafonné à 50 ms. Cela reste un callback de boucle de jeu : **pas encore un hook Havok par sous-pas**.
- Couples articulaires avec tenseurs d'inertie monde et impulsions opposées, correction du demi-tour, limites d'impulsion proportionnelles au temps, état nettoyé au chargement/désactivation.
- `[General] bLivingBalance=1` (par défaut 0, exige `bLivingReactions=1`) : une courte tentative de maintien de l'équilibre si le ragdoll d'un humain vivant est déjà dynamique, sans forcer le changement de motion type, ni empêcher le jeu de reprendre ses animations.
- `[Stand] bBraceEnvironment=1` (par défaut 0, exige `bTerrainAware=1`) : cible des mains sur une surface accessible pendant la chute. Pas de saisie verrouillée ni de contrainte physique main-mur ; le moteur résout les contacts.
- Appuis expérimentaux : contact environnemental plus rayon vers une surface proche sous le pied. Cela ne prouve toujours pas la normale/force du contact.
- Tests ajoutés : horloge, demi-tour, couple anisotrope et conservation du moment angulaire, cible de protection.

Références horloge : [xNVSE Hooks_Gameplay.cpp](https://github.com/xNVSE/NVSE/blob/master/nvse/nvse/Hooks_Gameplay.cpp), [GameAPI.cpp](https://github.com/xNVSE/NVSE/blob/master/nvse/nvse/GameAPI.cpp). Les offsets et appels natifs restent à tester avec FalloutNV.exe 1.4.0.525. Le mode expérimental doit rester désactivé si le jeu présente des erreurs. Les tests hors jeu ne remplacent pas les tests Havok réels.

## Nouveautés 0.9.0-alpha (expérimentales)

- Correction du plafond de force des jambes : une réduction commune des deux impulsions préserve la quantité de mouvement.
- Option `[Stand] bTerrainAware=1` (désactivée par défaut, aussi dans le MCM) : les pieds doivent être en contact avec un corps de l'environnement, et un rayon vertical cherche la surface du prochain pas. Si le rayon ne confirme pas une surface praticable, le pas n'est pas lancé.
- Tests hors jeu : conservation de la quantité de mouvement, filtrage des contacts et hauteur des marches. Le mannequin ne valide pas les appels Havok natifs.

**À valider dans le jeu** : comparer avec l'option désactivée sur terrain plat, marches, pentes, bord de falaise, près d'un mur et avec plusieurs PNJ. Les contacts n'exposent pas encore de normale ni de force de support ; un mur peut donc être pris pour un appui. Les raycasts natifs sont fondés sur JIP LN NVSE ([havok.h](https://github.com/jazzisparis/JIP-LN-NVSE/blob/main/internal/havok.h), [jip_core.cpp](https://github.com/jazzisparis/JIP-LN-NVSE/blob/main/internal/jip_core.cpp), [netimmerse.cpp](https://github.com/jazzisparis/JIP-LN-NVSE/blob/main/internal/netimmerse.cpp)). Le filtre, le résultat cdBody et la disponibilité des contacts restent à vérifier en jeu. Pas de hook de pas physique Havok ni de mélange d'animation des vivants supplémentaire dans cette version.

## Prérequis

- Fallout New Vegas 1.4.0.525, xNVSE 6.1 ou plus récent (6.4.9 installé ici)
- NV Compatibility Skeleton (squelette humain avec ses 18 corps physiques)
- Pour compiler : Visual Studio 2022 avec le C++ (déjà installé)

## Compiler

```
build.cmd
```

Le script produit `build\NVReactiveRagdoll.dll` (32 bits), le copie dans `dist\Data\NVSE\Plugins\`, place le .ini dans `dist\Data\Config\` et le menu dans `dist\Data\MCM\`, et dans le mod Mod Organizer `NV Reactive Ragdoll (dev)` s'il existe. Le .ini du mod MO2 n'est jamais écrasé : tes réglages restent.

## Tester les calculs hors du jeu

```
test.cmd
```

Compile `src\main.cpp` avec ses tests (`src\tests.inl`) et les lance : les vrais calculs du plugin tournent sur un mannequin simulé (muscles d'articulation, jambes qui portent, retenue, pas du bon côté, perte d'équilibre). Pas d'articulations ni de décor : ça vérifie les signes et la stabilité, pas le rendu en jeu.

## Faire le paquet à publier

```
package.cmd
```

Compile, puis crée `dist\NVReactiveRagdoll-<version>.zip` (racine = dossier Data : `NVSE\Plugins\` avec la DLL et la licence, `Config\` avec le .ini, `MCM\` avec le menu). La version vient de `kVersionName` dans `src\main.cpp`. La description pour Nexus est dans [docs/nexus-description.bbcode](docs/nexus-description.bbcode).

## Installer l’alpha

Télécharger l’artefact **NVReactiveRagdoll-Windows-x86** du dernier run réussi sur [GitHub Actions](https://github.com/XENOR31-Toulouse/FNV-RAGDOLL-FESTIVAL/actions). Extraire le ZIP extérieur d’artefact GitHub, puis installer `NVReactiveRagdoll-0.35.0-alpha.zip` avec MO2 ou Vortex. Le téléchargement des artefacts nécessite un accès au dépôt ; leur rétention est de 14 jours. Aucun ESP à activer. Désactiver Ragdolls, conserver NV Compatibility Skeleton et xNVSE. En cas de mise à jour, sauvegarder l’ancien INI et vérifier `[General] bEnabled=1`, `[Death] bAdaptiveDeaths=1`, `[Balance] bEnabled=1` et `[Muscles] bOnDeath=1` ; conserver les options natives expérimentales à 0 pour le premier essai. [Protocole de validation](docs/validation-v035.md).

## Compatibilité

- **Ragdolls** : à désactiver, ce mod le remplace. Le journal prévient s'il est actif.
- **Explosion Reactions** : détecté ; les PNJ vivants touchés par une explosion lui sont laissés (`bYieldToExplosionReactions` dans `[Compatibility]`).
- **Awesome / Dramatic Staggering** : compatibles, ils ne remplacent que les animations de coup du jeu.
- **Squelette** : au premier coup sur un humain, le journal vérifie qu'il porte bien ses corps physiques (18 avec NV Compatibility Skeleton).

## Tester en jeu

1. Dans Mod Organizer : active **NV Reactive Ragdoll (dev)** et désactive **Ragdolls**.
2. Lance le jeu, charge une partie près de PNJ.
3. Vise un PNJ et appuie sur **F8** : la liste de ses corps physiques s'écrit dans le journal.
4. Appuie sur **F7** : le PNJ visé reçoit une poussée au torse, puis ses corps sont listés à nouveau.
5. Tire sur des PNJ : chaque coup ajoute une ligne au journal, avec la charge accumulée et la réaction choisie (tressaille, titube, tombe, meurt). Essaie un pistolet, une rafale, un fusil à pompe de près et une attaque puissante en mêlée. Tue-en aussi quelques-uns : un coup fatal est marqué « FATAL », puis une ligne « Mort de … » dit si la poussée a été appliquée au ragdoll de mort, et après combien de millisecondes.
6. Quitte le jeu et lis `NVReactiveRagdoll.log` dans le dossier du jeu (`E:\SteamLibrary\steamapps\common\Fallout New Vegas\`).

Ce qu'il faut regarder dans le journal : la colonne « anime(keyframed) » ou « dynamique ». Le moteur ne peut pousser que des corps dynamiques. Si tous les corps d'un PNJ vivant restent « anime » même juste après un coup, c'est que le Ragdoll Feedback natif ne suffit pas, et on passe au plan B de la conception.

## Réglages

**En jeu** : menu pause, *Mod Configuration*, page **NV Reactive Ragdoll** (10 pages, 116 options : tous les réglages du .ini). Il faut [The Mod Configuration Menu](https://www.nexusmods.com/newvegas/mods/42507) et [MCM Extender](https://www.nexusmods.com/newvegas/mods/93642) ; sans eux, le mod marche quand même, réglable par le fichier. Les changements s'appliquent à la fermeture du menu pause.

**Fichier** : `Data\Config\NVReactiveRagdoll.ini` (c'est là que le menu écrit), relu à chaque chargement de partie et dès qu'il change. Un .ini à l'ancienne place (`NVSE\Plugins\`, version 0.1.0) est encore lu s'il n'y en a pas dans `Config\`. La section `[RagdollAnim]` écrit les réglages natifs du jeu qui pilotent le mélange animation / physique ; le journal affiche leurs valeurs avant et après.

Le menu est généré par `python tools\make_mcm.py` à partir du .ini (valeurs par défaut) : à relancer après avoir ajouté un réglage au menu.

## Sources et licence

GPL-3.0. Les offsets du jeu viennent de JIP LN NVSE (GPL-3) et de xNVSE. Idées reprises de Skyrim Delirium (GPL-3), Precision et PLANCK. Les sources de référence sont clonées dans `deps\` (hors Git).
