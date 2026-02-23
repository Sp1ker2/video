import re

from bs4 import BeautifulSoup

from app.config import STATISTICSTIMES_URL
from app.scrapers.base import BaseScraper, CountryData


class StatisticsTimesScraper(BaseScraper):
    async def scrape(self) -> list[CountryData]:
        html = await self.fetch_html(STATISTICSTIMES_URL)
        soup = BeautifulSoup(html, "html.parser")

        table = soup.find("table", id="table_id")
        if not table:
            raise RuntimeError("Could not find table with id='table_id' on statisticstimes.com")

        tbody = table.find("tbody")
        rows = tbody.find_all("tr") if tbody else table.find_all("tr")
        countries: list[CountryData] = []

        for row in rows:
            cells = row.find_all("td")
            if len(cells) < 9:
                continue

            name = cells[0].get_text(strip=True)
            name = re.sub(r"\[.*?\]", "", name).strip()
            if not name:
                continue

            pop_text = cells[1].get_text(strip=True).replace(",", "")
            pop_text = re.sub(r"\[.*?\]", "", pop_text).strip()

            continent = cells[8].get_text(strip=True)
            if not continent:
                continue

            try:
                population = int(pop_text)
            except ValueError:
                continue

            countries.append(CountryData(name=name, population=population, region=continent))

        return countries
