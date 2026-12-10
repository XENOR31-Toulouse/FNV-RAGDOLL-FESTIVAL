# Validation 0.12.0-alpha

Ce protocole est a realiser sur une sauvegarde de test de Fallout New Vegas 1.4.0.525. Le plugin utilise des offsets natifs : aucun test hors jeu ne garantit la securite des appels Havok. Ne pas publier sur Nexus avant les essais.

## Compilation

- Sur la branche `euphoria-physics-v0.9`, lancer `test.cmd`, puis `package.cmd`. Sur GitHub, consulter Actions / Windows x86 build and tests : le ZIP n'est fourni que si les tests et la compilation reussissent.
- Installer le ZIP dans MO2 en tant que mod distinct, garder l'ancienne version desactivee pour revenir en arriere. Desactiver Ragdolls, garder NV Compatibility Skeleton et xNVSE. Ne pas supprimer la sauvegarde originale.
- Verifier le journal `NVReactiveRagdoll.log` : version 0.12.0-alpha, OnHit ok, squelette humain et gravite.

## Essais progressifs

| Etape | Reglages | Essai | Resultat a observer |
|---|---|---|---|
| A | Trois options experimentales a 0, bLivingReactions=0 | PNJ humain sur sol plat ; plusieurs morts, 30/60/120 FPS si possible | Reactions variables, pas de projection artificielle ni de chute qui fige |
| B | Stand:bTerrainAware=1 | Sol plat, escalier, pente, bord du vide, mur | Appuis et pas adaptes ; pas de marche dans le vide ; si absence totale de pas, comparer A |
| C | Stand:bBraceEnvironment=1 en plus de B | Chute pres d'un mur, d'un meuble, d'une rambarde | Main vers une surface a portee, aucun verrouillage ni teleportation |
| D | General:bLivingReactions=1 et General:bLivingBalance=1 | PNJ vivant, coups legers et renversement ; F8 pour lire les corps dynamiques | Si le moteur ne rend pas les os dynamiques, aucune nouvelle prise de controle ; si oui, courte tentative de maintien puis retour aux animations |
| E | Memes reglages, pause/console et VATS | Ouvrir puis fermer la pause pendant une reaction ; ralenti | Pas de saut de reaction ni d'impulsion de rattrapage a la reprise |
| F | bEnabled=0 pendant une reaction ; recharger une sauvegarde | Verification des valeurs et du journal | Plus de reaction du plugin et restauration des valeurs natives encore sous son controle |
| G | Plusieurs acteurs, creatures et changements de cellule | Test de stabilite pendant plusieurs minutes | Pas de crash, de posture bloquee, de references anciennes ni de croissance continue des temps CPU |

Pour D, le jeu doit deja fournir du feedback dynamique. Si F8 indique uniquement `anime(keyframed)`, essayer `[RagdollAnim] bRagdollFeedback=1` dans le fichier de configuration (ligne commentee par defaut). Attention : c'est un reglage natif global ; le retirer si conflit. Le plugin ne force pas directement le motion type des os.

En cas d'erreur, couper les trois options experimentales, relancer et reproduire avec A. Conserver le journal, le crash log (si disponible), la liste des mods et le lieu exact du test. Le reflexe main-mur ne cree pas de contrainte de saisie ; la synchronisation reste basee sur la boucle moteur xNVSE et non les sous-pas Havok. Les raycasts, le filtrage des contacts et l'horloge native doivent etre valides dans le jeu avant de les activer par defaut.
