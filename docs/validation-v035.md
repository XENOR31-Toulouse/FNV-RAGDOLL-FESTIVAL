# Validation 0.35.0-alpha — candidate de test en jeu

Cette version clot les fonctionnalites planifiees du controleur de mort. Les tests numeriques et le paquet ne constituent pas une validation des contraintes, des offsets ou du comportement reel de Havok.

## Installation

- Fallout New Vegas 1.4.0.525, xNVSE, NV Compatibility Skeleton.
- Installer le ZIP interieur produit par GitHub Actions dans MO2/Vortex, racine Data. Desactiver Ragdolls et toute ancienne DLL du mod.
- Avec un ancien INI, sauvegarder puis tester les valeurs fournies dans le paquet. MCM et MCM Extender facultatifs.
- Par defaut : morts adaptatives actives, vivants vanilla, modes de contact et horloge native experimentaux a 0.
- Confirmer la version 0.35.0-alpha dans NVReactiveRagdoll.log.

## Essais a realiser

| Situation | Attendu | A relever |
| --- | --- | --- |
| Mort debout immobile puis en course | Perte de force, pas lies au desequilibre | Pas de glissement/oscillation persistante |
| Mort avec jambe affaiblie | Appui asymetrique, genou qui cede | Pas d'extension impossible |
| Chute avant/arriere/laterale | Protection directionnelle | Tete, bras, bassin |
| Choc du bras, tronc, tete ou jambe en bas de chute | Relachement local plausible | Pas de rebond ajoute |
| Escaliers, pente, rebond, roulade | Trajectoire native, muscles moins resistants | Pas de main traversant le sol ni de remise debout artificielle |
| Corps pose puis nouvelle chute | Pause des efforts, pas de minuterie relancee | Fin passive |
| Feu, electricite, explosion, creatures | Reactions propres intactes | Pas de regression |
| Plusieurs acteurs, 30/60/120 FPS, menu pause, changement de zone | Budget borne, recalage propre | FPS, logs, crashs |
| bEnabled=0, bAdaptiveDeaths=0, reprise avec valeurs par defaut | Controle historique / vanilla selon le reglage | Aucune reaction persistante |

Pour chaque anomalie : version, liste des mods physiques, squelette, INI, log, scenario reproductible, video si possible. Comparer les modes natifs experimentaux seulement apres validation du mode par defaut. Ne pas publier comme stable avant ces essais.

## Limites

Les regions de contact sont inferrees via les vitesses des os bas et du centre de masse. Les contacts natifs, quand actives, n'indiquent ni point ni normale exacte. La roulade reste une classification cinematique. Aucun coefficient de restitution ni collision n'est change par ce controleur. Les seuils doivent etre ajustes apres essais en jeu.
