# Validation 0.34.0-alpha

Comparer au 0.33 avec bAdaptiveDeaths=1, fSag et fFallPose par defaut, modes natifs experimentaux a 0.

- Agonie debout : comparer faiblesse symetrique, jambe gauche ou droite touchee, coups supplementaires, et chute prematuree apres une forte poussee. Le bassin doit s'abaisser graduellement, la jambe chargee faible ceder, et les appuis restants ne pas etre artificialises.
- Observer la flexion des genoux, le passage de la pose debout a la chute, et les contacts avec escaliers et sol. Le guidage ne force aucun angle articulaire ; il conserve le plan de flexion existant quand il est marque.
- Comparer fSag=0 (pas d'abaissement cible ni guidage de genou ajoute), fFallPose=0 et les valeurs habituelles. La baisse de force demeure independante de fSag. Le mode historique bAdaptiveDeaths=0 conserve son controleur.
- Verifier a 30/60/120 FPS ; un impact ne doit pas relancer la vitalite ni la duree de maintien. Le recalage temporel conserve la faiblesse mais invalide les observations de contact precedentes. Tester la reaction d'un squelette modifie et les changements de niveau.
- Le relachement est heuristique, pas un calcul biomecanique de couple maximal. Les contacts et la portee par defaut restent estimes.

Tests hors moteur : enveloppe, asymetrie, charge, bornes, lissage, autorite articulaire et mannequin. Aucune validation dans FalloutNV.exe.
