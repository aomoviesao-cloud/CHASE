"""Canonical identifiers for site records and generated data."""


def canonical_site_id(site_id):
    # Earlier site data inherited a misspelling of Libertalia.
    return 'libertalia' if site_id == 'liberitalia' else site_id
