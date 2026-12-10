# Validation 0.16.0-alpha

Commencer avec le protocole 0.12 et toutes les nouvelles options a 0. Utiliser une sauvegarde de test et un profil MO2 distinct. Tester une option a la fois.

| Option | Prerequis | Test |
|---|---|---|
| bNativeFeedback | General:bLivingReactions=1, bLivingBalance=1 ; RagdollAnim:bRagdollFeedback=1 si necessaire | Sur un humain vivant, coups moderes. Journal "Feedback natif", F8 pour les os dynamiques. Un profil de feedback incomplet peut laisser les jambes animees : le controleur partiel ne modifie que les os dynamiques. Verifier le retour naturel a la marche/combat. |
| bHavokClock | Aucun, commencer sans les autres options | Comparer 30/60/120 FPS, VATS, changements de cellule et pause. Si les reactions se figent, couper l'option ; le temps PSI et le thread doivent etre valides en jeu. |
| bGripEnvironment | Stand:bTerrainAware=1, bBraceEnvironment=1 | Chute contre rambarde ou meuble. Accroche uniquement apres contact, maximum 450 ms, lache si surcharge/extension ou contact perdu ; pas de suspension infinie. |
| bRecoveryAssist | General:bLivingReactions=1, Stand:bTerrainAware=1 | Renversement non fatal ; mains et pieds se preparent au relever. Le moteur peut reprendre ses animations avant la fin. Ne jamais bloquer le personnage au sol. |
| bContactSupport | Stand:bTerrainAware=1 | Quadrupedes, monstres et robots. Comparer les reactions sans et avec l'option, sol/escaliers, projections. Sans contact, l'agonie debout s'arrete. |

Les contacts ne fournissent toujours pas leur normale ni l'effort normal. Les ressorts d'accroche ne sont pas des contraintes natives. Le temps PSI est lu depuis la boucle principale, pas un callback de sous-pas : pas de garantie avec un moteur multithread modifie. Ne pas combiner avec Multithreaded Physics NV avant validation. Les 0x00C7B6A0 et structures sont documentes par fnv_decomp, le DLL n'a pas encore ete teste avec FalloutNV.exe. Le hook profond, l'IK complete, le relever entierement autonome et les modeles dedies par espece restent des objectifs.
