from app.config import RESTCOUNTRIES_URL
from app.scrapers.base import BaseScraper, CountryData


class RestCountriesScraper(BaseScraper):
    async def scrape(self) -> list[CountryData]:
        data = await self.fetch_json(RESTCOUNTRIES_URL)

        countries: list[CountryData] = []
        for item in data:
            name = item.get("name", {}).get("common", "")
            population = item.get("population", 0)
            region = item.get("region", "")

            if not name or not region or population <= 0:
                continue

            countries.append(CountryData(name=name, population=population, region=region))

        return countries
