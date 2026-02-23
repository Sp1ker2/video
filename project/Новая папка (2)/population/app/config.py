import os

DATABASE_URL = os.environ.get(
    "DATABASE_URL",
    "postgresql+asyncpg://postgres:postgres@localhost:5432/population",
)

DATA_SOURCE = os.environ.get("DATA_SOURCE", "wikipedia")

WIKIPEDIA_URL = (
    "https://en.wikipedia.org/w/api.php"
    "?action=parse&oldid=1215058959&prop=text&format=json"
)

STATISTICSTIMES_URL = (
    "https://statisticstimes.com/demographics/countries-by-population.php"
)

RESTCOUNTRIES_URL = "https://restcountries.com/v3.1/all?fields=name,population,region"
