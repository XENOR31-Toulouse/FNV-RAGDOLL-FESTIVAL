# Validation 0.31.0-alpha

Comparer au 0.30 avec bAdaptiveDeaths=1 et modes natifs experimentaux a 0.

- Humains : observer bras et jambes tendus ou replies, chutes pres d'un mur, escaliers, prise d'appui, pose initiale accroupie et plusieurs tailles de squelettes. La marge de 5 % concerne les distances mesurees entre centres de masse, pas les limites anatomiques reelles.
- La correction de portee n'annule pas une vitesse externe : un choc, une contrainte native ou une collision peuvent toujours etirer le membre. Elle retire une partie de l'extension ajoutee par les muscles, apres projection P/L. Deux passes bornent le cout et ne garantissent pas la satisfaction exacte de contraintes couplees. Le plafond commun reste applique ensuite.
- Comparer main sur blessure, protection durant la chute et pas de rattrapage : verifier que la pose ne lutte plus excessivement contre le geste, que les mouvements ne deviennent pas trop mous et que la jambe porteuse reste efficace.
- Changement de squelette et option de pose desactivee : les mesures ne doivent pas etre reutilisees avec un autre ordre d'os. Les corrections de portee s'appliquent seulement si le snapshot de vitesses couvre un corps entierement dynamique.
- Comparer plusieurs acteurs avec bPerformanceLog=1 ; aucun gain CPU reel n'est mesure ici.

Tests numeriques isoles et mannequins. Aucun nouvel offset, hook ou vraie contrainte articulaire Havok. Aucun essai dans FalloutNV.exe.
