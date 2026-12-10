# Validation 0.19.0-alpha

Tester d'abord les parametres d'installation (aucun mode experimental). Comparer au 0.18 dans le meme lieu et avec la meme sauvegarde.

- Coup fatal sur humanoide debout, courant, assis, ou deja a terre ; le journal doit confirmer l'application quand le torse devient dynamique. Pas de maintien debout forcé sur un acteur assis. Tester aussi arme lourde, coup leger, tete, tronc, jambes et bras, sans chercher une animation unique.
- Comparer la variation des reactions avec bAdaptiveDeaths=1 puis 0. Des coups identiques peuvent donner des reactions differentes, mais le maintien et les pas doivent suivre l'equilibre.
- Comparer des squelettes avec des nombres d'os differents : l'impulsion totale ne doit pas etre multipliee par les voisins. Si les reactions sont trop faibles, regler les impulsions dans le MCM seulement apres comparaison.
- Mort pendant la course : pas de double acceleration. Coups successifs pendant l'agonie : pas de prolongation du maintien.
- Chutes : bras vers le sens de deplacement, protection avant contact. Le point de visée n'est pas une vraie IK ni une garantie contre les obstacles.

La capture reste une photographie au moment du callback OnHit ; si le moteur a deja remplace la pose, le controleur se replie sans forcer une agonie debout. Les fonctions natives experimentales restent a tester separement. Aucun test in-game execute ici.
