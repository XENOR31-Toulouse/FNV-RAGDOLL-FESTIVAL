# Validation 0.18.0-alpha

Commencer par validation-v016.md, avec les options experimentales a 0. Tester sur une sauvegarde et un profil MO2 distincts.

- Terrain : activer bTerrainAware, comparer sol plat, marches, bord du vide, passage etroit et caisse mobile. Un pas peut etre raccourci ou decale. Si les appuis cessent completement, verifier la correspondance rayon/contact ; couper l'option.
- Accroche : activer bBraceEnvironment et bGripEnvironment. Comparer un mur fixe et un objet mobile. L'accroche reste bornee a 450 ms, cesse sans contact et ne doit pas produire de teleportation ou vitesse extreme.
- Creatures : activer bContactSupport avec bTerrainAware. Examiner les lignes "Profil creature" du journal pour chiens, radscorpions, deathclaws, robots et variantes moddees. Un squelette non reconnu doit rester sans support experimental. Ce sont des profils morphologiques, pas encore des comportements specifiques a chaque espece.
- Performances : activer bPerformanceLog et observer "PERF muscles" avec 1, 4, 8 et eventuellement 12 ou 24 acteurs. Les mesures couvrent la boucle de muscles, pas toutes les operations du plugin ni le rendu du jeu. Revenir a 8 si la charge augmente.
- Relever : activer bRecoveryAssist avec reactions des vivants et terrain ; verifier que les mains et pieds en appui restent porteurs et que le controleur rend la main au jeu. F8 ajoute le temps PSI et les 16 premiers octets des deux fonctions natives, pour verifier un futur hook sans patcher le jeu.
- Tester la desactivation a chaud des muscles, le chargement de sauvegardes et le changement de cellule.

Le temps PSI est toujours echantillonne, pas un callback de chaque sous-pas. La saisie est une contrainte virtuelle de vitesse au point, non une contrainte native. Les sources disponibles ne suffisent pas a verifier un patch binaire et le verrouillage de monde. Aucune ecriture directe du code executable n'est installee. Le relever reste une assistance au relever natif. Ne pas publier comme version stable avant validation.
