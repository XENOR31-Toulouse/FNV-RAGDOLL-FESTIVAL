# Validation 0.29.0-alpha

Comparer au 0.28 avec bAdaptiveDeaths=1 et options experimentales a 0. Les morts restent actives par defaut et aucune nouvelle option n'est requise.

## Essais vivants, optionnels
- Activer bLivingReactions et bLivingBalance pour les reactions non mortelles. Tester coups legers et renversements, changement de squelette, retour de knockedState a zero, mort pendant reaction et desactivation du mod. Les taches de chute attendent l'etat natif et rendent la main sans modifier cet etat.
- Activer bNativeFeedback separement : feedback partiel, membre dynamique avec parent anime, annulation d'une ancienne demande par remplacement de tache. Le plugin ne force pas l'arret du feedback du moteur. Tester les conflits avec les autres plugins.
- Activer bTerrainAware et bRecoveryAssist pour les essais de preparation au relever. Tester personnage sur le dos, sur le ventre, en glissade, appuis fixes et mobiles. La vitesse relative doit etre basse ; le redressement demande 100 ms d'appui confirme. Si le contact disparait, les muscles de relevage attendent. Les cibles des membres sont limitees par leur portee.
- Observer le retour natif a l'animation et la disparition des efforts du plugin. Aucun controle autonome complet du relevage. Aucun nouvel offset ni hook.
- Mesurer bPerformanceLog et observer les cas de forte charge.

Les tests hors jeu verifient la logique de cycle de vie, les generations de taches, les enveloppes d'autorite et le filtrage des etats de recuperation. Ils ne valident pas les transitions Havok/xNVSE en jeu.