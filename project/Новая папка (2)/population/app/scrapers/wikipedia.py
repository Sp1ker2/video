import re

from bs4 import BeautifulSoup

from app.config import WIKIPEDIA_URL
from app.scrapers.base import BaseScraper, CountryData


class WikipediaScraper(BaseScraper):
    async def scrape(self) -> list[CountryData]:
        data = await self.fetch_json(WIKIPEDIA_URL)

        html = data["parse"]["text"]["*"]
        soup = BeautifulSoup(html, "html.parser")

        table = soup.find("table", class_="wikitable")
        if not table:
            raise RuntimeError("Could not find wikitable on the Wikipedia page")

        rows = table.find_all("tr")
        countries: list[CountryData] = []

        for row in rows[1:]:
            cells = row.find_all("td")
            if len(cells) < 5:
                continue

            region = cells[4].get_text(strip=True)
            if not region:
                continue

            name = cells[0].get_text(strip=True)
            name = re.sub(r"\[.*?\]", "", name).strip()

            pop_text = cells[2].get_text(strip=True).replace(",", "").replace("\u2212", "-")
            pop_text = re.sub(r"\[.*?\]", "", pop_text).strip()

            try:
                population = int(pop_text)
            except ValueError:
                continue

            countries.append(CountryData(name=name, population=population, region=region))

        return countries
