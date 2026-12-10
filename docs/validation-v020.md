# Validation 0.20.0-alpha

Reprendre validation-v019.md. Garder bAdaptiveDeaths=1 et toutes les options natives experimentales a 0 pour commencer.

- Chutes longues et corps projetes : pas de mouvements de sol en plein vol. Une fois la posture basse et stable, chercher "au sol" dans le journal ; si la detection reste incertaine le controleur rend la main au jeu.
- Tester un corps au sol qui est repousse ou tombe d'une plateforme : les gestes au sol doivent s'interrompre, sans rallonger la duree.
- Comparer les membres replies avec plusieurs squelettes : les longueurs de reference ne doivent pas diminuer au cours du temps.
- Tester OnDeath sans impact connu (script de test, chute), puis un impact fatal normal : jamais deux reactions initiales, aucune poussee inventee pour la mort sans impact. Verifier "Ecoute OnDeath : ok" au chargement du plugin. Les scripts qui ne declenchent pas OnDeath ne sont pas couverts.
- Tester bTerrainAware=1 a part : une posture basse doit aussi correspondre a un contact natif du torse ou du bassin. Sans contact, les mouvements au sol peuvent etre volontairement absents.

Les tests du mannequin verifient la logique de phase et les longueurs, pas les contacts du moteur ni l'ordre des callbacks. Pas de nouveau hook ou offset natif.
