"""Source-relative Blender editions. These are presentation-only rigid mesh derivatives."""

FINISH = {
    'ground/rigs/t90.glb': ('t90', 'On the Russian tank edition only: regraded the original camouflage in its authored UVs. Added rotating axle caps and radial stamped-metal paint/normal charts, recessed deck louvers, pressed fender lids and a cinched canvas roll on the moving rear turret shelf.'),
    'aviation/apache.glb': ('aviation-apache', 'Lifted the original olive paint while retaining its normal and occlusion maps. Fitted physical gaskets to the original tandem glazing, graded the panes, and added vent banks and side steps to the fixed cabin shell.'),
}


def derivative(source):
    return source.parent / 'workshop' / source.name


def notice(credit, changes):
    lines=[f'{credit["title"]} — {credit["author"]}',credit['source'],f'{credit["license"]} | {credit["license_url"]}']
    lines.extend(credit[k] for k in ('originalAuthor','creator_profile','notice','copyright','attribution','distribution') if credit.get(k))
    return '\n'.join([*lines,credit['changes'],changes])
